// Non-realtime renders of slagverk's UGens for the null tests and CPU checks (run in sclang on the norns).
// ~nrt.(path, secs, ugen, args, voices, rate, action): `voices` copies of `ugen` (a class name symbol), each triggered
// by Impulse.ar(rate) (rate 0 = one hit at sample 0) with `args` after the trigger (vel first for 909s), summed to one
// channel, 48 kHz float WAV. The plugin is loaded from the script folder (-U), not from the installed copy.
~nrt = { |path, secs = 2, ugen = \SlagBd808, args, voices = 1, rate = 0, action|
	var def, score, opts, cls = ugen.asClass;
	args = args ? [];
	def = SynthDef(\slagnrt, {
		Out.ar(0, Mix.fill(voices, { cls.ar(Impulse.ar(rate), *args) }))
	});
	score = Score([
		[0.0, [\d_recv, def.asBytes]],
		[0.0, [\s_new, \slagnrt, 1000, 0, 0]],
		[secs, [\c_set, 0, 0]]
	]);
	opts = ServerOptions.new.numOutputBusChannels_(1).sampleRate_(48000)
		.ugenPluginsPath_(["/usr/local/lib/SuperCollider/plugins", "/home/we/dust/code/slagverk/ugens/bin"]);
	score.recordNRT(nil, path, sampleRate: 48000, headerFormat: "WAV", sampleFormat: "float", options: opts,
		duration: secs, action: action);
};
"nrt ready".postln;
