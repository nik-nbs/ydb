#include "skeleton_loggedrec.h"
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_index_forms.h>
#include <ydb/core/blobstorage/vdisk/hullop/blobstorage_hull.h>
#include <ydb/core/blobstorage/vdisk/common/vdisk_response.h>
#include <ydb/core/blobstorage/vdisk/common/circlebufresize.h>
#include <ydb/library/wilson_ids/wilson.h>

namespace NKikimr {

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // ILoggedRec -- interface for a record that has been written to the
    // recovery log.
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    ILoggedRec<TSstIndex>::ILoggedRec(TLsnSeg seg, bool confirmSyncLogAlso)
        : Seg(seg)
        , ConfirmSyncLogAlso(confirmSyncLogAlso)
    {}

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecVPut -- incapsulates TEvVPut replay action (for small blobs)
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecVPut<TSstIndex>::TLoggedRecVPut(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            const TLogoBlobID &id,
            const TIngress &ingress,
            TRope &&buffer,
            std::optional<ui64> checksum,
            std::unique_ptr<TEvBlobStorage::TEvVPutResult> result,
            const TActorId &recipient,
            ui64 recipientCookie,
            NWilson::TTraceId traceId,
            NKikimrBlobStorage::EPutHandleClass handleClass,
            const TVDiskID& vdiskId,
            const TIntrusivePtr<TVDiskConfig>& config,
            const TVDiskContextPtr& vctx)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Id(id)
        , Ingress(ingress)
        , Buffer(std::move(buffer))
        , Checksum(checksum)
        , Result(std::move(result))
        , Recipient(recipient)
        , RecipientCookie(recipientCookie)
        , Span(TWilson::VDiskInternals, std::move(traceId), "VDisk.Log.Put")
        , HandleClass(handleClass)
    {
        if (NWilson::TSpan* wilsonSpan = Span.GetWilsonSpanPtr()) {
            wilsonSpan->Attribute("blob_id", id.ToString());
            wilsonSpan->Attribute("group_id", vctx->GroupId.GetRawId());
            wilsonSpan->Attribute("vdisk_id", vdiskId.ToString());
            wilsonSpan->Attribute("storage_pool", config->BaseInfo.StoragePoolName);
            wilsonSpan->Attribute("handle_class", NKikimrBlobStorage::EPutHandleClass_Name(handleClass));
        }
    }

    template <class TSstIndex>
    void TLoggedRecVPut<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        TLogoBlobID genId(Id, 0);
        hull.AddLogoBlob(ctx, genId, Id.PartId(), Ingress, Buffer, Checksum, this->Seg.Point());

        YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_PUT, "TEvVPut: reply;",
            {"VDiskLogPrefix", hull.GetHullCtx()->VCtx->VDiskLogPrefix},
            {"id", Id},
            {"msg", Result->ToString()},
            {"marker", "BSVSLR01"});

        Span.EndOk();
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, Recipient, Result.release(), RecipientCookie, vCtx, HandleClass);
    }

    template <class TSstIndex>
    NWilson::TTraceId TLoggedRecVPut<TSstIndex>::GetTraceId() const {
        return Span.GetTraceId();
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecVPut -- incapsulates TEvVPut replay action (for small blobs)
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecVMultiPutItem<TSstIndex>::TLoggedRecVMultiPutItem(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            const TLogoBlobID &id,
            const TIngress &ingress,
            TRope &&buffer,
            std::optional<ui64> checksum,
            TReply result,
            const TActorId &recipient,
            ui64 recipientCookie,
            NWilson::TTraceId traceId,
            NKikimrBlobStorage::EPutHandleClass handleClass,
            const TVDiskID& vdiskId,
            const TIntrusivePtr<TVDiskConfig>& config,
            const TVDiskContextPtr& vctx)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Id(id)
        , Ingress(ingress)
        , Buffer(std::move(buffer))
        , Checksum(checksum)
        , Result(std::move(result))
        , Recipient(recipient)
        , RecipientCookie(recipientCookie)
        , Span(TWilson::VDiskInternals, std::move(traceId), "VDisk.Log.MultiPutItem")
    {
        if (NWilson::TSpan* wilsonSpan = Span.GetWilsonSpanPtr()) {
            wilsonSpan->Attribute("blob_id", Id.ToString());
            wilsonSpan->Attribute("group_id", vctx->GroupId.GetRawId());
            wilsonSpan->Attribute("vdisk_id", vdiskId.ToString());
            wilsonSpan->Attribute("storage_pool", config->BaseInfo.StoragePoolName);
            wilsonSpan->Attribute("handle_class", NKikimrBlobStorage::EPutHandleClass_Name(handleClass));
        }
    }

    template <class TSstIndex>
    void TLoggedRecVMultiPutItem<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        TLogoBlobID genId(Id, 0);
        hull.AddLogoBlob(ctx, genId, Id.PartId(), Ingress, Buffer, Checksum, this->Seg.Point());

        Span.EndOk();
        if (Result.Batch) {
            Result.Batch->Send(ctx, hull.GetHullCtx()->VCtx);
        } else if (Result.Item) {
            YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_PUT, "TEvVMultiPut: item reply;",
                {"VDiskLogPrefix", hull.GetHullCtx()->VCtx->VDiskLogPrefix},
                {"id", Id},
                {"msg", Result.Item->ToString()},
                {"marker", "BSVSLR02"});
            ctx.Send(Recipient, Result.Item.release(), 0, RecipientCookie);
        }
    }

    template <class TSstIndex>
    NWilson::TTraceId TLoggedRecVMultiPutItem<TSstIndex>::GetTraceId() const {
        return Span.GetTraceId();
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecVPut -- incapsulates TEvVPut replay action (for huge blobs)
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecVPutHuge<TSstIndex>::TLoggedRecVPutHuge(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            const TActorId &hugeKeeperId,
            TEvHullLogHugeBlob::TPtr ev,
            const TVDiskID& vdiskId,
            const TIntrusivePtr<TVDiskConfig>& config,
            const TVDiskContextPtr& vctx)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , HugeKeeperId(hugeKeeperId)
        , Ev(ev)
        , Span(TWilson::VDiskInternals, std::move(Ev->TraceId), "VDisk.Log.PutHuge")
    {
        if (NWilson::TSpan* wilsonSpan = Span.GetWilsonSpanPtr()) {
            wilsonSpan->Attribute("blob_id", Ev->Get()->LogoBlobID.ToString());
            wilsonSpan->Attribute("group_id", vctx->GroupId.GetRawId());
            wilsonSpan->Attribute("vdisk_id", vdiskId.ToString());
            wilsonSpan->Attribute("storage_pool", config->BaseInfo.StoragePoolName);
            wilsonSpan->Attribute("handle_class", NKikimrBlobStorage::EPutHandleClass_Name(
                    Ev->Get()->HandleClass));
        }
    }

    template <class TSstIndex>
    void TLoggedRecVPutHuge<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        TEvHullLogHugeBlob *msg = Ev->Get();

        TLogoBlobID genId(msg->LogoBlobID, 0);
        hull.AddHugeLogoBlob(ctx, genId, msg->Ingress, msg->HugeBlob, this->Seg.Point());
        // notify huge keeper
        if (msg->HugeBlob != TDiskPart()) {
            ctx.Send(HugeKeeperId, NActors::NewEvent<TEvHullHugeBlobLogged>(msg->WriteId, msg->HugeBlob, this->Seg.Point(), true));
        }

        YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_PUT, "TEvVPut: false",
            {"VDiskLogPrefix", hull.GetHullCtx()->VCtx->VDiskLogPrefix},
            {"result", msg->Result->ToString()},
            {"marker", "BSVSLR03"});
        Span.EndOk();
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, msg->OrigClient, msg->Result.release(), msg->OrigCookie, vCtx, msg->HandleClass);
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecVBlock -- incapsulates TEvVBlock replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecVBlock<TSstIndex>::TLoggedRecVBlock(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            ui64 tabletId,
            ui32 gen,
            ui64 issuerGuid,
            std::unique_ptr<TEvBlobStorage::TEvVBlockResult> result,
            const TActorId &recipient,
            ui64 recipientCookie)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , TabletId(tabletId)
        , Gen(gen)
        , IssuerGuid(issuerGuid)
        , Result(std::move(result))
        , Recipient(recipient)
        , RecipientCookie(recipientCookie)
    {}

    template <class TSstIndex>
    void TLoggedRecVBlock<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        auto replySender = [&ctx, &vCtx] (const TActorId &id, ui64 cookie, NWilson::TTraceId, IEventBase *msg) {
            SendVDiskResponse(ctx, id, msg, cookie, vCtx, {});
        };

        hull.AddBlockCmd(ctx, TabletId, Gen, IssuerGuid, this->Seg.Point(), replySender);

        if (Result) {
            YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_BLOCK, "TEvVBlock",
                {"VDiskLogPrefix", hull.GetHullCtx()->VCtx->VDiskLogPrefix},
                {"result", Result->ToString()},
                {"marker", "BSVSLR04"});
            SendVDiskResponse(ctx, Recipient, Result.release(), RecipientCookie, vCtx, {});
        }
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecVCollectGarbage -- incapsulates TEvVCollectGarbage replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecVCollectGarbage<TSstIndex>::TLoggedRecVCollectGarbage(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            TBarrierIngress ingress,
            std::unique_ptr<TEvBlobStorage::TEvVCollectGarbageResult> result,
            TEvBlobStorage::TEvVCollectGarbage::TPtr origEv)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Ingress(ingress)
        , Result(std::move(result))
        , OrigEv(origEv)
        , Span(TWilson::VDiskInternals, std::move(OrigEv->TraceId), "VDisk.LoggedRecVCollectGarbage")
    {}

    template <class TSstIndex>
    void TLoggedRecVCollectGarbage<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        NKikimrBlobStorage::TEvVCollectGarbage &record = OrigEv->Get()->Record;
        hull.AddGCCmd(ctx, record, Ingress, this->Seg);

        YDB_LOG_DEBUG_CTX_COMP(ctx, NKikimrServices::BS_VDISK_GC, "TEvVCollectGarbage",
            {"VDiskLogPrefix", hull.GetHullCtx()->VCtx->VDiskLogPrefix},
            {"result", Result->ToString()},
            {"marker", "BSVSLR05"});
        Span.EndOk();
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, OrigEv->Sender, Result.release(), OrigEv->Cookie, vCtx, {});
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecLocalSyncData -- incapsulates TEvLocalSyncData replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecLocalSyncData<TSstIndex>::TLoggedRecLocalSyncData(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            std::unique_ptr<TEvLocalSyncDataResult> result,
            TEvLocalSyncData::TPtr origEv,
            TActorId syncLogActorId)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Result(std::move(result))
        , OrigEv(origEv)
        , Span(TWilson::VDiskInternals, std::move(OrigEv->TraceId), "VDisk.LoggedRecLocalSyncData")
        , SyncLogActorId(syncLogActorId)
    {}

    template <class TSstIndex>
    void TLoggedRecLocalSyncData<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        auto replySender = [&ctx, &vCtx] (const TActorId &id, ui64 cookie, NWilson::TTraceId, IEventBase *msg) {
            SendVDiskResponse(ctx, id, msg, cookie, vCtx, {});
        };

        hull.RemoveLocalSyncDataInFlight(
            OrigEv->Get()->LogoBlobsSize, OrigEv->Get()->BlocksSize, OrigEv->Get()->BarriersSize);

#ifdef UNPACK_LOCALSYNCDATA
        hull.AddSyncDataCmd(ctx, std::move(OrigEv->Get()->Extracted), this->Seg, replySender);
#else
        hull.AddSyncDataCmd(ctx, OrigEv->Get()->Data, this->Seg, replySender);
#endif
        Span.EndOk();
        SendVDiskResponse(ctx, OrigEv->Sender, Result.release(), OrigEv->Cookie, vCtx, {});
        TActivationContext::Send(std::unique_ptr<IEventHandle>(OrigEv->Forward(SyncLogActorId).Release()));
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecAnubisOsirisPut -- incapsulates TEvAnubisOsirisPut replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecAnubisOsirisPut<TSstIndex>::TLoggedRecAnubisOsirisPut(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            const THullDbInsert &insert,
            std::unique_ptr<TEvAnubisOsirisPutResult> result,
            TEvAnubisOsirisPut::TPtr origEv)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Insert(insert)
        , Result(std::move(result))
        , OrigEv(origEv)
    {}

    template <class TSstIndex>
    void TLoggedRecAnubisOsirisPut<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        hull.AddLogoBlob(ctx, Insert.Id, Insert.Ingress, this->Seg);
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, OrigEv->Sender, Result.release(), OrigEv->Cookie, vCtx, {});
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecPhantoms -- incapsulates TEvDetectedPhantomBlob replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecPhantoms<TSstIndex>::TLoggedRecPhantoms(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            TEvDetectedPhantomBlob::TPtr origEv)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , OrigEv(origEv)
    {}

    template <class TSstIndex>
    void TLoggedRecPhantoms<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        TEvDetectedPhantomBlob *msg = OrigEv->Get();
        hull.CollectPhantoms(ctx, msg->Phantoms, this->Seg);
        TActivationContext::Send(IEventHandle::Create(TEvBlobStorage::EvDetectedPhantomBlobCommitted, 0, OrigEv->Sender, {},
            nullptr, OrigEv->Cookie));
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecDelLogoBlobDataSyncLog -- incapsulates TEvDelLogoBlobDataSyncLog replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecDelLogoBlobDataSyncLog<TSstIndex>::TLoggedRecDelLogoBlobDataSyncLog(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            const THullDbInsert &insert,
            std::unique_ptr<TEvDelLogoBlobDataSyncLogResult> result,
            const TActorId &recipient,
            ui64 recipientCookie)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , Insert(insert)
        , Result(std::move(result))
        , Recipient(recipient)
        , RecipientCookie(recipientCookie)
    {}

    template <class TSstIndex>
    void TLoggedRecDelLogoBlobDataSyncLog<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        hull.AddLogoBlob(ctx, Insert.Id, Insert.Ingress, this->Seg);
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, Recipient, Result.release(), RecipientCookie, vCtx, {});
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecAddBulkSst -- incapsulates TEvAddBulkSst replay action
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    TLoggedRecAddBulkSst<TSstIndex>::TLoggedRecAddBulkSst(
            TLsnSeg seg,
            bool confirmSyncLogAlso,
            typename TEvAddBulkSst<TSstIndex>::TPtr ev)
        : ILoggedRec<TSstIndex>(seg, confirmSyncLogAlso)
        , OrigEv(ev)
    {}

    template <class TSstIndex>
    void TLoggedRecAddBulkSst<TSstIndex>::Replay(THull<TSstIndex> &hull, const TActorContext &ctx) {
        hull.AddBulkSst(ctx, OrigEv->Get()->Essence, this->Seg);
        const auto& vCtx = hull.GetHullCtx()->VCtx;
        SendVDiskResponse(ctx, OrigEv->Sender, NActors::NewEvent<TEvAddBulkSstResult>(), OrigEv->Cookie, vCtx, {});
    }

    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLoggedRecsVault -- cookie manager for LoggedRecs that are in flight
    ///////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    class TLoggedRecsVault<TSstIndex>::TImpl {
    public:
        TImpl()
            : Queue(64)
        {}

        ~TImpl() {
            while (!Queue.Empty()) {
                delete Queue.Top().second;
                Queue.Top().second = nullptr;
                Queue.Pop();
            }
        }

        intptr_t Put(ILoggedRec<TSstIndex> *rec) {
            Y_DEBUG_ABORT_UNLESS(rec);
            intptr_t id = ++Counter;
            Queue.Push(TItem(id, rec));
            return id;
        }

        ILoggedRec<TSstIndex> *Extract(intptr_t id) {
            Y_ABORT_UNLESS((id == Extracted + 1) && !Queue.Empty(), "id# %" PRIu64 " Extracted# %" PRIu64, id, Extracted);
            Extracted = id;

            TItem item = Queue.Top();
            Queue.Pop();
            Y_ABORT_UNLESS(item.first == id);
            return item.second;
        }

        std::optional<ui64> GetLastLsnInFlight() const {
            return Queue.Empty() ? std::optional<ui64>() : std::optional<ui64>(Queue.Back().second->Seg.Last);
        }

    private:
        using TItem = std::pair<intptr_t, ILoggedRec<TSstIndex>*>;
        using TQueue = TAllocFreeQueue<TItem>;
        TQueue Queue;
        intptr_t Counter = 0;
        intptr_t Extracted = 0;
    };

    template <class TSstIndex>
    TLoggedRecsVault<TSstIndex>::TLoggedRecsVault()
        : Impl(new TImpl)
    {}

    template <class TSstIndex>
    TLoggedRecsVault<TSstIndex>::~TLoggedRecsVault() = default;

    template <class TSstIndex>
    intptr_t TLoggedRecsVault<TSstIndex>::Put(ILoggedRec<TSstIndex> *rec) {
        return Impl->Put(rec);
    }

    template <class TSstIndex>
    ILoggedRec<TSstIndex> *TLoggedRecsVault<TSstIndex>::Extract(intptr_t id) {
        return Impl->Extract(id);
    }

    template <class TSstIndex>
    std::optional<ui64> TLoggedRecsVault<TSstIndex>::GetLastLsnInFlight() const {
        return Impl->GetLastLsnInFlight();
    }

#define INSTANTIATE(TSstIndex) \
    template class ILoggedRec<TSstIndex>; \
    template class TLoggedRecVPut<TSstIndex>; \
    template class TLoggedRecVMultiPutItem<TSstIndex>; \
    template class TLoggedRecVPutHuge<TSstIndex>; \
    template class TLoggedRecVBlock<TSstIndex>; \
    template class TLoggedRecVCollectGarbage<TSstIndex>; \
    template class TLoggedRecLocalSyncData<TSstIndex>; \
    template class TLoggedRecAnubisOsirisPut<TSstIndex>; \
    template class TLoggedRecPhantoms<TSstIndex>; \
    template class TLoggedRecDelLogoBlobDataSyncLog<TSstIndex>; \
    template class TLoggedRecAddBulkSst<TSstIndex>; \
    template class TLoggedRecsVault<TSstIndex>;
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

} // NKikimr
