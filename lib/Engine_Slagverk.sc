// slagverk's norns engine: kits of 8 monophonic drum voices (docs/design.md › Kits and voices).
//
// Each voice that isn't `off` is one persistent synth running its UGen, retriggered by its trigger input, so a
// retrigger behaves as the original module does. A hit is a tiny `slag_trig` synth that writes one impulse (height =
// velocity) into the voice's own 2-channel audio bus with OffsetOut: channel 0 = hit, channel 1 = choke. Hits go out
// as timestamped bundles `delay` seconds ahead, so they land sample-accurately and the Lua -> sclang jitter is gone.
//
// Per voice (as Audiogrid's Drum Machine VCA): out = sig * velocity * level * kit level, left * min(1, 1 - pan),
// right * min(1, 1 + pan). Velocity also goes to the 909s' DSP (their accent) as a control set in the same bundle:
// the UGens read it once per block, at the block's start, so it is set before the impulse arrives.
// Choke: a hit sends a choke impulse to the other voices in its group (1-4); their gate closes in ~15 ms.
//
// Commands (kit ids are any integer, voices 1-8, params 1-n in the module's order with Tape last):
//   kit_new(kit) kit_free(kit) kit_level(kit, level)
//   voice(kit, voice, engine)       engine = a UGen name from SlagVoices.list (e.g. SlagBd808) or `off`
//   param(kit, voice, n, value)     level(kit, voice, v)  pan(kit, voice, v)  choke(kit, voice, group)
//   trig(kit, voice, velocity)      delay(seconds)        0 = no timestamp (lands at the next block start)

SlagKit {
	var <group, <buses, <synths, <names, <levels, <pans, <chokes, <>klevel = 1;

	*new { |target| ^super.new.init(target) }

	init { |target|
		group = Group.tail(target);
		buses = Array.fill(8, { Bus.audio(target.server, 2) });
		synths = Array.newClear(8);
		names = Array.fill(8, \off);
		levels = Array.fill(8, 1);
		pans = Array.fill(8, 0);
		chokes = Array.fill(8, 0);
	}

	free {
		group.free;
		buses.do(_.free);
	}
}

Engine_Slagverk : CroneEngine {
	var kits, defs, <>delay = 0.01;

	*new { |context, doneCallback| ^super.new(context, doneCallback) }

	alloc {
		var s = context.server;
		kits = Dictionary.new;
		defs = Dictionary.new;

		// One impulse at the bundle's exact sample, then gone.
		SynthDef(\slag_trig, { |bus, val = 1|
			OffsetOut.ar(bus, Impulse.ar(0) * val);
			Line.kr(0, 0, ControlDur.ir, doneAction: 2);  // (FreeSelf.kr(1) never fires: it starts from its input)
		}).add;

		SlagVoices.list.do { |row|
			var name = row[0], defaults = row[1], hasVel = row[2];
			defs[name] = defaults.size;
			SynthDef(("slag_" ++ name).asSymbol, { |out, bus|
				var in = In.ar(bus, 2);
				var hit = in[0] > 0;
				var amp = Latch.ar(in[0], hit);
				var open = 1 - SetResetFF.ar(in[1] > 0, hit);
				var ps = defaults.collect { |d, i| ("p" ++ (i + 1)).asSymbol.kr(d) };
				var args = (if(hasVel) { [\vel.kr(1)] } { [] }) ++ ps;
				var sig = name.asClass.ar(hit, *args);
				var pan = \pan.kr(0, 0.01);
				sig = sig * amp * EnvGen.ar(Env.asr(0, 1, 0.015), open) * \level.kr(1, 0.01) * \klevel.kr(1, 0.01);
				Out.ar(out, [sig * min(1, 1 - pan), sig * min(1, 1 + pan)]);
			}).add;
		};
		s.sync;

		this.addCommand(\kit_new, "i", { |m| if(kits[m[1]].isNil) { kits[m[1]] = SlagKit(context.xg) } });
		this.addCommand(\kit_free, "i", { |m| kits.removeAt(m[1]) !? _.free });
		this.addCommand(\kit_level, "if", { |m| this.withKit(m[1], { |k| k.klevel = m[2]; k.group.set(\klevel, m[2]) }) });
		this.addCommand(\voice, "iis", { |m| this.withVoice(m[1], m[2], { |k, i| this.setEngine(k, i, m[3].asSymbol) }) });
		this.addCommand(\param, "iiif", { |m|
			this.withVoice(m[1], m[2], { |k, i| k.synths[i] !? _.set(("p" ++ m[3]).asSymbol, m[4]) })
		});
		this.addCommand(\level, "iif", { |m| this.withVoice(m[1], m[2], { |k, i| k.levels[i] = m[3]; k.synths[i] !? _.set(\level, m[3]) }) });
		this.addCommand(\pan, "iif", { |m| this.withVoice(m[1], m[2], { |k, i| k.pans[i] = m[3]; k.synths[i] !? _.set(\pan, m[3]) }) });
		this.addCommand(\choke, "iii", { |m| this.withVoice(m[1], m[2], { |k, i| k.chokes[i] = m[3] }) });
		this.addCommand(\trig, "iif", { |m| this.withVoice(m[1], m[2], { |k, i| this.hit(k, i, m[3]) }) });
		this.addCommand(\delay, "f", { |m| delay = max(0, m[1]) });
	}

	withKit { |id, func| kits[id] !? func }

	withVoice { |id, voice, func|
		var k = kits[id], i = voice - 1;
		if(k.notNil and: { i >= 0 and: { i < 8 } }) { func.(k, i) };
	}

	setEngine { |k, i, name|
		k.synths[i] !? _.free;
		k.synths[i] = nil;
		if(defs[name].isNil) { name = \off };
		k.names[i] = name;
		if(name != \off) {
			k.synths[i] = Synth(("slag_" ++ name).asSymbol, [\out, context.out_b.index, \bus, k.buses[i].index,
				\level, k.levels[i], \pan, k.pans[i], \klevel, k.klevel], k.group, \addToTail);
		};
	}

	hit { |k, i, vel|
		var x = k.synths[i], g = k.chokes[i];
		if(x.isNil or: { vel <= 0 }) { ^this };
		vel = min(vel, 1);
		context.server.makeBundle(if(delay > 0) { delay } { nil }, {
			x.set(\vel, vel);
			Synth(\slag_trig, [\bus, k.buses[i].index, \val, vel], k.group, \addToHead);
			if(g > 0) {
				8.do { |j|
					if(j != i and: { k.chokes[j] == g } and: { k.synths[j].notNil }) {
						Synth(\slag_trig, [\bus, k.buses[j].index + 1, \val, 1], k.group, \addToHead);
					};
				};
			};
		});
	}

	free {
		kits.do(_.free);
		kits.clear;
	}
}
