// render/frozen_params.h - the parameter numbers of BBrigadier 1.2, frozen (Eugene 2026-12-29)
// A parameter's number is what hosts store in automation: CLAP / VST3 id = engine index, on the MPC the index itself.
// `regress` fails when one of these moves, disappears or is renamed. NEVER edit a line to make it pass. Until 1.2 is
// released the list may be regenerated; after that a new parameter goes at the very end (after the last global), or
// gets a CLAP id of its own: a new LANE parameter shifts all of lane B and the globals.
#pragma once

static const char* const kFrozenParams[] = {
    "exshape", "extune", "exfine", "exnoise", "nrate", "exext", "exlvl", "edly",   // 0
    "eatt", "edec", "esus", "erel", "evel", "x2on", "blend", "x2shape",   // 8
    "x2tune", "x2fine", "x2noise", "x2nrate", "x2lvl", "x2dly", "x2att", "x2dec",   // 16
    "x2sus", "x2rel", "x2vel", "incut", "rtune", "rfine", "fb", "fbtrack",   // 24
    "pol", "stages", "hiss", "rdamp", "fbcut", "drive", "mix", "pan",   // 32
    "level", "lshape", "lrate", "lpitch", "lfbcut", "epitch", "voices", "analog",   // 40
    "spread", "glide", "legato", "bend", "spmode", "assign", "steal", "keeplow",   // 48
    "sendch", "senddl", "l1mode", "l1div", "l2shape", "l2rate", "l2mode", "l2div",   // 56
    "m1src", "m1dst", "m1dep", "m2src", "m2dst", "m2dep", "m3src", "m3dst",   // 64
    "m3dep", "m4src", "m4dst", "m4dep", "m5src", "m5dst", "m5dep", "m6src",   // 72
    "m6dst", "m6dep", "m7src", "m7dst", "m7dep", "m8src", "m8dst", "m8dep",   // 80
    "m9src", "m9dst", "m9dep", "m10src", "m10dst", "m10dep", "m11src", "m11dst",   // 88
    "m11dep", "m12src", "m12dst", "m12dep", "m13src", "m13dst", "m13dep", "m14src",   // 96
    "m14dst", "m14dep", "m15src", "m15dst", "m15dep", "m16src", "m16dst", "m16dep",   // 104
    "f1cut", "f1res", "f1env", "f1key", "f1vel", "f1mode", "f1drv", "f1acc",   // 112
    "f1dly", "f1att", "f1dec", "f1sus", "f1rel", "f2cut", "f2res", "f2env",   // 120
    "f2key", "f2vel", "f2mode", "f2drv", "f2acc", "f2dly", "f2att", "f2dec",   // 128
    "f2sus", "f2rel", "heat", "color", "detune", "atramp", "ofcut", "ofres",   // 136
    "ofenv", "ofkey", "ofvel", "ofmode", "ofdrv", "ofacc", "ofdly", "ofatt",   // 144
    "ofdec", "ofsus", "ofrel", "f1model", "f2model", "ofmodel", "unison", "unidet",   // 152
    "uniwid", "exwarp", "exsync", "exfold", "x2warp", "x2sync", "x2fold", "ampon",   // 160
    "adly", "aatt", "adec", "asus", "arel", "avel", "aamt", "sendca",   // 168
    "grmix", "grpos", "grscan", "grsize", "grdens", "grspread", "grpitch", "grfrz",   // 176
    "gr2mix", "gr2pos", "gr2scan", "gr2size", "gr2dens", "gr2spread", "gr2pitch", "gr2frz",   // 184
    "bbdchip", "bbdcomp", "bbdbl", "ex1on", "lmute", "pretube", "predrv", "tbass",   // 192
    "tmid", "ttreb", "amptube", "ampdrv", "tpres", "tsag", "stiff", "bright",   // 200
    "hammix", "hamhard", "hammass", "hampos", "hamthud", "hamthz", "smpmix", "smpfile",   // 208
    "smpstart", "smplen", "smpkey", "smptune", "smp2mix", "smp2file", "smp2start", "smp2len",   // 216
    "smp2key", "smp2tune", "harm", "harmrt", "spill", "spillamt", "fmmix", "fmpunch",   // 224
    "fmdepth", "fmratio", "fmdly", "fmatt", "fmdec", "fmsus", "fmrel", "fmamt",   // 232
    "ham2mix", "ham2hard", "ham2mass", "ham2pos", "ham2thud", "ham2thz", "fm2mix", "fm2punch",   // 240
    "fm2depth", "fm2ratio", "fm2dly", "fm2att", "fm2dec", "fm2sus", "fm2rel", "fm2amt",   // 248
    "pgexc", "pgout", "pgmod", "pgres", "b_exshape", "b_extune", "b_exfine", "b_exnoise",   // 256
    "b_nrate", "b_exext", "b_exlvl", "b_edly", "b_eatt", "b_edec", "b_esus", "b_erel",   // 264
    "b_evel", "b_x2on", "b_blend", "b_x2shape", "b_x2tune", "b_x2fine", "b_x2noise", "b_x2nrate",   // 272
    "b_x2lvl", "b_x2dly", "b_x2att", "b_x2dec", "b_x2sus", "b_x2rel", "b_x2vel", "b_incut",   // 280
    "b_rtune", "b_rfine", "b_fb", "b_fbtrack", "b_pol", "b_stages", "b_hiss", "b_rdamp",   // 288
    "b_fbcut", "b_drive", "b_mix", "b_pan", "b_level", "b_lshape", "b_lrate", "b_lpitch",   // 296
    "b_lfbcut", "b_epitch", "b_voices", "b_analog", "b_spread", "b_glide", "b_legato", "b_bend",   // 304
    "b_spmode", "b_assign", "b_steal", "b_keeplow", "b_sendch", "b_senddl", "b_l1mode", "b_l1div",   // 312
    "b_l2shape", "b_l2rate", "b_l2mode", "b_l2div", "b_m1src", "b_m1dst", "b_m1dep", "b_m2src",   // 320
    "b_m2dst", "b_m2dep", "b_m3src", "b_m3dst", "b_m3dep", "b_m4src", "b_m4dst", "b_m4dep",   // 328
    "b_m5src", "b_m5dst", "b_m5dep", "b_m6src", "b_m6dst", "b_m6dep", "b_m7src", "b_m7dst",   // 336
    "b_m7dep", "b_m8src", "b_m8dst", "b_m8dep", "b_m9src", "b_m9dst", "b_m9dep", "b_m10src",   // 344
    "b_m10dst", "b_m10dep", "b_m11src", "b_m11dst", "b_m11dep", "b_m12src", "b_m12dst", "b_m12dep",   // 352
    "b_m13src", "b_m13dst", "b_m13dep", "b_m14src", "b_m14dst", "b_m14dep", "b_m15src", "b_m15dst",   // 360
    "b_m15dep", "b_m16src", "b_m16dst", "b_m16dep", "b_f1cut", "b_f1res", "b_f1env", "b_f1key",   // 368
    "b_f1vel", "b_f1mode", "b_f1drv", "b_f1acc", "b_f1dly", "b_f1att", "b_f1dec", "b_f1sus",   // 376
    "b_f1rel", "b_f2cut", "b_f2res", "b_f2env", "b_f2key", "b_f2vel", "b_f2mode", "b_f2drv",   // 384
    "b_f2acc", "b_f2dly", "b_f2att", "b_f2dec", "b_f2sus", "b_f2rel", "b_heat", "b_color",   // 392
    "b_detune", "b_atramp", "b_ofcut", "b_ofres", "b_ofenv", "b_ofkey", "b_ofvel", "b_ofmode",   // 400
    "b_ofdrv", "b_ofacc", "b_ofdly", "b_ofatt", "b_ofdec", "b_ofsus", "b_ofrel", "b_f1model",   // 408
    "b_f2model", "b_ofmodel", "b_unison", "b_unidet", "b_uniwid", "b_exwarp", "b_exsync", "b_exfold",   // 416
    "b_x2warp", "b_x2sync", "b_x2fold", "b_ampon", "b_adly", "b_aatt", "b_adec", "b_asus",   // 424
    "b_arel", "b_avel", "b_aamt", "b_sendca", "b_grmix", "b_grpos", "b_grscan", "b_grsize",   // 432
    "b_grdens", "b_grspread", "b_grpitch", "b_grfrz", "b_gr2mix", "b_gr2pos", "b_gr2scan", "b_gr2size",   // 440
    "b_gr2dens", "b_gr2spread", "b_gr2pitch", "b_gr2frz", "b_bbdchip", "b_bbdcomp", "b_bbdbl", "b_ex1on",   // 448
    "b_lmute", "b_pretube", "b_predrv", "b_tbass", "b_tmid", "b_ttreb", "b_amptube", "b_ampdrv",   // 456
    "b_tpres", "b_tsag", "b_stiff", "b_bright", "b_hammix", "b_hamhard", "b_hammass", "b_hampos",   // 464
    "b_hamthud", "b_hamthz", "b_smpmix", "b_smpfile", "b_smpstart", "b_smplen", "b_smpkey", "b_smptune",   // 472
    "b_smp2mix", "b_smp2file", "b_smp2start", "b_smp2len", "b_smp2key", "b_smp2tune", "b_harm", "b_harmrt",   // 480
    "b_spill", "b_spillamt", "b_fmmix", "b_fmpunch", "b_fmdepth", "b_fmratio", "b_fmdly", "b_fmatt",   // 488
    "b_fmdec", "b_fmsus", "b_fmrel", "b_fmamt", "b_ham2mix", "b_ham2hard", "b_ham2mass", "b_ham2pos",   // 496
    "b_ham2thud", "b_ham2thz", "b_fm2mix", "b_fm2punch", "b_fm2depth", "b_fm2ratio", "b_fm2dly", "b_fm2att",   // 504
    "b_fm2dec", "b_fm2sus", "b_fm2rel", "b_fm2amt", "b_pgexc", "b_pgout", "b_pgmod", "b_pgres",   // 512
    "mode", "split", "master", "chrate", "chdepth", "chtime", "chfb", "chret",   // 520
    "dlsync", "dltime", "dldiv", "dlfb", "dltone", "dlmod", "dlping", "dlret",   // 528
    "chtodl", "chlow", "chhigh", "dllow", "dlhigh", "quality", "chon", "dlon",   // 536
    "splitfade", "dlduck", "dlduckrel", "dlmode", "dltaps", "dlspread", "dlramp", "dlslap",   // 544
    "dlswell", "skin", "caflame", "cadepth", "capitch", "caspread", "caret", "calid",   // 552
    "caon", "chtoca", "dltoca", "rvon", "rveng", "rvsize", "rvdecay", "rvtone",   // 560
    "rvpre", "rvamt", "casize", "carate", "casoft", "cahmode", "cav1", "cav2",   // 568
    "cav3", "caharm", "camotion", "cacolour", "catoch", "catodl", "xyx", "xyy",   // 576
    "chchip", "chstages", "chcomp", "chbleed", "dlchip", "dlstages", "dlcomp", "dlbleed",   // 584
    "pgfx", "notice", "cpuload", "dice",   // 592
};
