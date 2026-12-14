#pragma once

#include "defs.h"
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_idxsnap_it.h>
#include <ydb/core/blobstorage/vdisk/hulldb/barriers/barriers_public.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_block.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_logoblob.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // Snapshots for DS (data structures) types for LogoBlobs, Blocks, Barriers
    //
    // TSstIndex is the in-memory LogoBlob SST index form the VDisk is instantiated with (hullds_fwd.h)
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    using TLogoBlobsSnapshot = TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
    using TBlocksSnapshot = TLevelIndexSnapshot<TKeyBlock, TMemRecBlock>;
    using TBarriersSnapshot = NBarriers::TBarriersDsSnapshot;

    template <class TSstIndex>
    struct THullQuerySnap {
        TLogoBlobsSnapshot<TSstIndex> LogoBlobsSnap;
        NBarriers::TMemViewSnap BarriersMemViewSnap;
    };

    ////////////////////////////////////////////////////////////////////////////
    // THullDsSnap
    // Union of all data structure snapshots
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    struct THullDsSnap {
        TIntrusivePtr<THullCtx> HullCtx;
        TLogoBlobsSnapshot<TSstIndex> LogoBlobsSnap;
        TBlocksSnapshot BlocksSnap;
        TBarriersSnapshot BarriersSnap;
    };

} // NKikimr

