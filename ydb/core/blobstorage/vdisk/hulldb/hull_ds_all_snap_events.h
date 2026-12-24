#pragma once

#include "hull_ds_all_snap.h"

namespace NKikimr {

    struct TEvTakeHullSnapshot :
        public TEventLocal<TEvTakeHullSnapshot, TEvBlobStorage::EvTakeHullSnapshot>
    {
        const bool Index;

        explicit TEvTakeHullSnapshot(bool index)
            : Index(index)
        {}
    };

    template <class TSstIndex>
    struct TEvTakeHullSnapshotResult :
        public TEventLocal<TEvTakeHullSnapshotResult<TSstIndex>, TEvBlobStorage::EvTakeHullSnapshotResult>
    {
        THullDsSnap<TSstIndex> Snap;

        explicit TEvTakeHullSnapshotResult(THullDsSnap<TSstIndex>&& snap)
            : Snap(std::move(snap))
        {}
    };

} // namespace NKikimr
