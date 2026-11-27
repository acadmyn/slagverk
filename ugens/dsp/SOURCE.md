# DSP sources

`drums808.h`, `drums909.h` and `tape909.h` are copied **unchanged** from Audiogrid (`native/rack-host`, commit 87e83b55), by the same author, GPL-3.0. They compile without the Rack SDK (`AG909_NO_RACK`); slagverk wraps them as SuperCollider UGens in `../src`.

`tools/render808.cc` is Audiogrid's native reference renderer (`native/drumfit/tr808/render.cc`), with only its include path changed. The null test compares the UGens against it.

Don't edit these files here. Change them upstream and copy them over again, so both stay identical.
