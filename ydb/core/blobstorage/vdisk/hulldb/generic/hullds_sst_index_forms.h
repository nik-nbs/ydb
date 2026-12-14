#pragma once

#include "hullds_sst_twolevel.h"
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
            case ESstIndexFormPolicy::TwoLevel:
                return f.template operator()<TTwoLevelLogoBlobSstIndex>();
            case ESstIndexFormPolicy::Packed:
                return f.template operator()<TPackedLogoBlobSstIndex>();
        }
        Y_ABORT("unexpected ESstIndexFormPolicy# %" PRIu32, static_cast<ui32>(policy));
    }

    // Explicitly instantiates X(TSstIndex) for every form, e.g.
    //   #define INSTANTIATE(TSstIndex) template class TFoo<TSstIndex>;
    //   VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#define VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(X) \
    X(::NKikimr::TTwoLevelLogoBlobSstIndex) \
    X(::NKikimr::TPackedLogoBlobSstIndex)

} // NKikimr
