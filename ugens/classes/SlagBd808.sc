// 808 bass drum (slagverk). Params are read when the trigger fires; tape is read every block.
SlagBd808 : UGen {
	*ar { |trig = 0, decay = 0.5, tone = 0.5, click = 0.5, sweep = 0.5, drive = 0.5, transpose = 0, tape = 0|
		if(trig.rate != \audio) { trig = K2A.ar(trig) };
		^this.multiNew('audio', trig, decay, tone, click, sweep, drive, transpose, tape)
	}
}
