#pragma once

#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_logoblob.h>

namespace NKikimr {

    template <class TSstIndex>
    struct TEvBulkSstsLoaded : public TEventLocal<TEvBulkSstsLoaded<TSstIndex>, TEvBlobStorage::EvBulkSstsLoaded> {
        using TSegmentPtr = TIntrusivePtr<TLevelSegment<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>>;

        TVector<TSegmentPtr> Segments;

        TEvBulkSstsLoaded(TVector<TSegmentPtr>&& segments)
            : Segments(std::move(segments))
        {}
    };

} // NKikimr
