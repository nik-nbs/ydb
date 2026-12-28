#pragma once

#include "hullds_sst_split.h"

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// The LogoBlob SST index forms a VDisk can be instantiated with (see hullds_fwd.h).
// Explicitly instantiates X(TSstIndex) for every form, e.g.
//   #define INSTANTIATE(TSstIndex) template class TFoo<TSstIndex>;
//   VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
#define VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(X) \
    X(::NKikimr::TSplitLogoBlobSstIndex)
