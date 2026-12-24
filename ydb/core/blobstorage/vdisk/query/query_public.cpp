#include "query_public.h"
#include "query_dumpdb.h"
#include "query_statdb.h"
#include "query_stathuge.h"
#include "query_stattablet.h"
#include "query_stream.h"
#include <ydb/core/blobstorage/vdisk/common/vdisk_response.h>
#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all.h>
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_index_forms.h>

using namespace NKikimrServices;

namespace NKikimr {

    // Extreme Query Declaration
    template <class TSstIndex>
    IActor *CreateLevelIndexExtremeQueryActor(
                std::shared_ptr<TQueryCtx> &queryCtx,
                const TActorId &parentId,
                THullQuerySnap<TSstIndex> &&querySnap,
                TEvBlobStorage::TEvVGet::TPtr &ev,
                std::unique_ptr<TEvBlobStorage::TEvVGetResult> result,
                TActorId replSchedulerId);

    // Range Query Declaration
    template <class TSstIndex>
    IActor *CreateLevelIndexRangeQueryActor(
                std::shared_ptr<TQueryCtx> &queryCtx,
                const TActorId &parentId,
                THullQuerySnap<TSstIndex> &&querySnap,
                TEvBlobStorage::TEvVGet::TPtr &ev,
                std::unique_ptr<TEvBlobStorage::TEvVGetResult> result,
                TActorId replSchedulerId);


    // NOTES
    // We have the following scenarios for the TEvVGet message:
    // 1. We are reading log. We don't know exact keys, so we are making range queries.
    //    We can read index only or with data. Suppose we don't ask for exact parts.
    // 2. We are reading log, but we do know exact keys. One TEvVGet contains multiple
    //    queries with exact keys. Keys are not necessary consecutive, but are close to
    //    each other. In this case we need to glue ChunkRead requests to optimize disk IO.
    //    A good way to implement it is to analyze index and glue requests to the same
    //    chunkIdx.
    // 3. We are reading data from large logoblobs. We know exact keys, we actively
    //    use shift/size.
    //
    // TODO: for a group of ExtremeQueries look at neighbours instead of LowerBound

    //////////////////////////////////////////////////////////////////////////////////////
    // CreateLevelIndexQueryActor
    //////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    static void ValidateReadQuery(
            TReadQueryKeepChecker &&keepChecker,
            const TIntrusivePtr<THullCtx> &hullCtx,
            const TActorContext& ctx,
            const ::google::protobuf::RepeatedPtrField<::NKikimrBlobStorage::TExtremeQuery> &extremeQueries,
            const TLogoBlobsSnapshot<TSstIndex> *snapshot,
            bool suppressBarrierCheck)
    {
        typename TLogoBlobsSnapshot<TSstIndex>::TIndexForwardIterator it(hullCtx, snapshot);
        for (const auto& item : extremeQueries) {
            Y_VERIFY_S(item.HasId(), hullCtx->VCtx->VDiskLogPrefix);
            const TLogoBlobID& id = LogoBlobIDFromLogoBlobID(item.GetId());
            const TLogoBlobID& full = id.FullID();

            it.Seek(full);
            if (it.Valid() && it.GetCurKey() == full) {
                const TIngress& ingress = it.GetMemRec().GetIngress();
                const bool keep = ingress.KeepUnconditionally(TIngress::IngressMode(hullCtx->VCtx->Top->GType));
                TString explanation;
                if (!suppressBarrierCheck && !keepChecker(full, keep, &explanation)) {
                    YDB_LOG_INFO_CTX_COMP(ctx, NKikimrServices::BS_HULLRECS, VDISKP(hullCtx->VCtx->VDiskLogPrefix, "Db# LogoBlobs getting blob beyond the barrier id# %s ingress# %s barrier# %s", id.ToString().data(), ingress.ToString(hullCtx->VCtx->Top.get(), hullCtx->VCtx->ShortSelfVDisk, id).data(), explanation.data()));
                }
            }
        }
    }

    template <class TSstIndex>
    IActor *CreateLevelIndexQueryActor(
                    std::shared_ptr<TQueryCtx> &queryCtx,
                    TReadQueryKeepChecker &&keepChecker,
                    const TActorContext &ctx,
                    THullQuerySnap<TSstIndex> &&querySnap,
                    const TActorId &parentId,
                    TEvBlobStorage::TEvVGet::TPtr &ev,
                    std::unique_ptr<TEvBlobStorage::TEvVGetResult> result,
                    TActorId replSchedulerId) {

        const auto& record = ev->Get()->Record;
        if (queryCtx->HullCtx->BarrierValidation) {
            ValidateReadQuery(std::move(keepChecker), queryCtx->HullCtx, ctx, record.GetExtremeQueries(),
                &querySnap.LogoBlobsSnap, record.GetSuppressBarrierCheck());
        }

        if (record.HasRangeQuery()) {
            // we pass barriers snap to the query actor when we are doing range read -- we need barriers
            // to ensure that no blobs that are subject to GC are reported to the request origin actor
            return CreateLevelIndexRangeQueryActor(queryCtx, parentId, std::move(querySnap), ev, std::move(result),
                    replSchedulerId);
        } else if (record.ExtremeQueriesSize() > 0) {
            return CreateLevelIndexExtremeQueryActor(queryCtx, parentId, std::move(querySnap), ev, std::move(result),
                    replSchedulerId);
        } else {
            Y_ABORT_S(queryCtx->HullCtx->VCtx->VDiskLogPrefix << "Impossible case");
        }
    }

    //////////////////////////////////////////////////////////////////////////////////////
    // Check query correctness
    //////////////////////////////////////////////////////////////////////////////////////
    bool CheckVGetQuery(const NKikimrBlobStorage::TEvVGet &record) {
        bool hasRange = record.HasRangeQuery();
        bool hasExtreme = (record.ExtremeQueriesSize() > 0);

        // only one field must be non empty
        if (int(hasRange) + int(hasExtreme) != 1)
            return false;

        if (hasRange) {
            // check range query
            if (record.ExtremeQueriesSize() > 0)
                return false; // can't have both range and extreme

            const NKikimrBlobStorage::TRangeQuery &query = record.GetRangeQuery();
            if (!query.HasFrom() || !query.HasTo())
                return false;

            if (query.HasMaxResults() && query.GetMaxResults() == 0)
                return false;

            return true;
        }

        if (hasExtreme) {
            // check extreme queries
            if (record.ExtremeQueriesSize() == 0)
                return false; // we need to have one

            for (const auto& query : record.GetExtremeQueries()) {
                TLogoBlobID blobId = LogoBlobIDFromLogoBlobID(query.GetId());
                if (!TErasureType::IsCrcModeValid(blobId.CrcMode())) {
                    // We shouldn't be able to create TEvGet request with invalid CrcMode at all
                    // something went wrong
                    return false;
                }
            }

            return true;
        }

        return false;
    }


    ////////////////////////////////////////////////////////////////////////////
    // CreateDbStatActor HELPERS
    ////////////////////////////////////////////////////////////////////////////
    static inline void DbStatError(
            const TVDiskContextPtr &vctx,
            const TActorContext &ctx,
            TEvBlobStorage::TEvVDbStat::TPtr &ev,
            std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result)
    {
        result->SetError();
        YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_OTHER, VDISKP(vctx->VDiskLogPrefix, "TEvVDbStatResult: %s", result->ToString().data()));
        SendVDiskResponse(ctx, ev->Sender, result.release(), ev->Cookie, vctx, {});
    }

    // TSstIndex is the LogoBlob SST index form of the VDisk, TDbIndex is the form of the database itself
    template <class TSstIndex, class TKey, class TMemRec, class TDbIndex>
    static inline IActor *RunDbStatAction(
            const TIntrusivePtr<THullCtx> &hullCtx,
            const TActorContext &ctx,
            TLevelIndex<TKey, TMemRec, TDbIndex> &index,
            const TActorId &parentId,
            TEvBlobStorage::TEvVDbStat::TPtr &ev,
            std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result)
    {
        const NKikimrBlobStorage::TEvVDbStat &record = ev->Get()->Record;
        switch (record.GetAction()) {
            case NKikimrBlobStorage::DumpDb: {
                using TDumpActor = TLevelIndexDumpActor<TKey, TMemRec, TDbIndex>;
                return new TDumpActor(hullCtx, parentId, index.GetIndexSnapshot(), ev, std::move(result));
            }
            case NKikimrBlobStorage::StatDb: {
                return CreateLevelIndexStatActor<TSstIndex>(hullCtx, parentId, index.GetIndexSnapshot(), ev,
                    std::move(result));
            }
            default: {
                DbStatError(hullCtx->VCtx, ctx, ev, std::move(result));
                return nullptr;
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // CreateDbStatActor
    // Handle a TEvVDbStat query on Hull database snapshot
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    IActor *CreateDbStatActor(
            const THullDs<TSstIndex> &hullDs,
            const std::shared_ptr<THugeBlobCtx> &hugeBlobCtx,
            const TActorContext &ctx,
            const TActorId &parentId,
            TEvBlobStorage::TEvVDbStat::TPtr &ev,
            std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result) {
        const auto& hullCtx = hullDs.HullCtx;
        const NKikimrBlobStorage::TEvVDbStat &record = ev->Get()->Record;
        switch (record.GetType()) {
            case NKikimrBlobStorage::StatLogoBlobs:
                return RunDbStatAction<TSstIndex>(hullCtx, ctx, *hullDs.LogoBlobs, parentId, ev, std::move(result));

            case NKikimrBlobStorage::StatBlocks:
                return RunDbStatAction<TSstIndex>(hullCtx, ctx, *hullDs.Blocks, parentId, ev, std::move(result));

            case NKikimrBlobStorage::StatBarriers:
                return RunDbStatAction<TSstIndex>(hullCtx, ctx, *hullDs.Barriers, parentId, ev, std::move(result));

            case NKikimrBlobStorage::StatTabletType:
                return CreateTabletStatActor(hullDs, parentId, ev, std::move(result));

            case NKikimrBlobStorage::StatHugeType:
                return CreateHugeStatActor(hullCtx, hugeBlobCtx, parentId, hullDs.LogoBlobs->GetIndexSnapshot(),
                    ev, std::move(result));

            default:
                DbStatError(hullCtx->VCtx, ctx, ev, std::move(result));
                return nullptr;
        }
    }

    template <class TSstIndex>
    IActor *CreateMonStreamActor(THullDsSnap<TSstIndex>&& fullSnap, TEvBlobStorage::TEvMonStreamQuery::TPtr& ev) {
        return new TLevelIndexStreamActor<TSstIndex>(std::move(fullSnap), ev);
    }

#define INSTANTIATE(TSstIndex) \
    template IActor *CreateLevelIndexQueryActor<TSstIndex>(std::shared_ptr<TQueryCtx>&, TReadQueryKeepChecker&&, \
        const TActorContext&, THullQuerySnap<TSstIndex>&&, const TActorId&, TEvBlobStorage::TEvVGet::TPtr&, \
        std::unique_ptr<TEvBlobStorage::TEvVGetResult>, TActorId); \
    template IActor *CreateDbStatActor<TSstIndex>(const THullDs<TSstIndex>&, const std::shared_ptr<THugeBlobCtx>&, \
        const TActorContext&, const TActorId&, TEvBlobStorage::TEvVDbStat::TPtr&, \
        std::unique_ptr<TEvBlobStorage::TEvVDbStatResult>); \
    template IActor *CreateMonStreamActor<TSstIndex>(THullDsSnap<TSstIndex>&&, \
        TEvBlobStorage::TEvMonStreamQuery::TPtr&);
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

} // NKikimr
