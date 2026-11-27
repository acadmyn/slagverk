// Onset probe for timing tests (run in sclang on the norns, with the Slagverk engine loaded).
// ~probeStart.(): a synth at the head of the output group reads the engine output (bus 0-1), and reports the sample
// position of every onset to ~onsets: the amplitude envelope rising past 0.05, re-armed once it falls below 0.005
// (so use short sounds, e.g. claves, spaced further apart than their decay).
// ~probeStop.(): frees it and posts the intervals between onsets (in ms) as min / mean / max / std.
~onsets = List.new;
~probeStart = {
	var ctx = Crone.context;
	~probe !? _.free;
	~onsets = List.new;
	SynthDef(\slag_probe, {
		var sig = In.ar(0, 2).abs.sum;
		var pos = Phasor.ar(0, 1, 0, 2 ** 24);
		var on = Schmidt.ar(Amplitude.ar(sig, 0.00002, 0.01), 0.005, 0.05);  // SendReply fires on its rise
		SendReply.ar(on, '/slagprobe', [pos, sig]);
	}).add;
	OSCdef(\slagprobe, { |m| ~onsets.add(m[3]) }, '/slagprobe');
	fork { Crone.server.sync; ~probe = Synth(\slag_probe, [], ctx.og, \addToHead); "probe on".postln };
};
~probeStop = {
	var d, sr = Crone.server.sampleRate, mean, sd;
	~probe.free;
	OSCdef(\slagprobe).free;
	d = ~onsets.differentiate.drop(1).collect { |x| (if(x < 0) { x + (2 ** 24) } { x }) / sr * 1000 };
	if(d.size < 2) { "probe: % onsets".format(~onsets.size).postln } {
		mean = d.mean;
		sd = (d.collect { |x| (x - mean).squared }.mean).sqrt;
		"probe: % onsets, interval ms min % mean % max % std %".format(~onsets.size,
			d.minItem.round(0.01), mean.round(0.01), d.maxItem.round(0.01), sd.round(0.001)).postln;
	};
};
"probe ready".postln;
