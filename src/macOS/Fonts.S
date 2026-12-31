// Private font bytes, linked into both slices of the effect. No registration.
.section __TEXT,__const
.p2align 3
.private_extern _reRandRegular
.private_extern _reRandRegularLength
_reRandRegular:
.incbin "fonts/VocoUI-Regular.ttf"
_reRandRegularEnd:
.p2align 2
_reRandRegularLength:
.long _reRandRegularEnd - _reRandRegular
.p2align 3
.private_extern _reRandBold
.private_extern _reRandBoldLength
_reRandBold:
.incbin "fonts/VocoUI-Bold.ttf"
_reRandBoldEnd:
.p2align 2
_reRandBoldLength:
.long _reRandBoldEnd - _reRandBold
