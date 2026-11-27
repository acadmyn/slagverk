// Non-realtime render of SlagBd808 for the null test and the CPU check (run in sclang on the norns).
// ~nrt.(path, secs, voices, rate, params, action): `voices` copies, each triggered by Impulse.ar(rate) (rate 0 = one
// hit at sample 0), summed to one channel, 48 kHz float WAV. The UGen is loaded from the script folder (-U).
~nrt = { |path, secs = 2, voices = 1, rate = 0, params, action|
	var def, score, opts;
	params = params ? [0.5, 0.5, 0.5, 0.5, 0.5, 0, 0];
	def = SynthDef(\slagnrt, {
		Out.ar(0, Mix.fill(voices, { SlagBd808.ar(Impulse.ar(rate), *params) }))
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
