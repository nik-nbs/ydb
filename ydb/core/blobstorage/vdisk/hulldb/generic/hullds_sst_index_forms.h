#pragma once

#include "hullds_sst_split.h"
#include "hullds_sst_steplow.h"
#include "hullds_sst_packed.h"

#include <ydb/core/blobstorage/vdisk/common/vdisk_config.h>

#include <util/system/yassert.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // The LogoBlob SST index forms a VDisk can be instantiated with (see hullds_fwd.h).
    //
    // VisitLogoBlobSstIndexForm is the one place where the run-time policy becomes the compile-time form:
    // it calls f.template operator()<TSstIndex>(), e.g. with a lambda []<class TSstIndex>() { ... }.
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TFunc>
    decltype(auto) VisitLogoBlobSstIndexForm(ESstIndexFormPolicy policy, TFunc&& f) {
        switch (policy) {
            case ESstIndexFormPolicy::Split:
                return f.template operator()<TSplitLogoBlobSstIndex>();
            case ESstIndexFormPolicy::StepLow:
                return f.template operator()<TStepLowLogoBlobSstIndex>();
            case ESstIndexFormPolicy::Packed:
                return f.template operator()<TPackedLogoBlobSstIndex>();
        }
        Y_ABORT("unexpected ESstIndexFormPolicy# %" PRIu32, static_cast<ui32>(policy));
    }

    // Explicitly instantiates X(TSstIndex) for every form, e.g.
    //   #define INSTANTIATE(TSstIndex) template class TFoo<TSstIndex>;
    //   VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#define VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(X) \
    X(::NKikimr::TSplitLogoBlobSstIndex) \
    X(::NKikimr::TStepLowLogoBlobSstIndex) \
    X(::NKikimr::TPackedLogoBlobSstIndex)

} // NKikimr
