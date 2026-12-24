#include "scrub_actor_impl.h"

namespace NKikimr {

    template <class TSstIndex>
    std::optional<TRcBuf> TScrubCoroImpl<TSstIndex>::Read(const TDiskPart& part, TLogoBlobID hugeBlobId) {
        Y_VERIFY_S(part.ChunkIdx, ScrubCtx->VCtx->VDiskLogPrefix);
        Y_VERIFY_S(part.Size, ScrubCtx->VCtx->VDiskLogPrefix);
        auto msg = NActors::MakeEventUnique<NPDisk::TEvChunkRead>(ScrubCtx->PDiskCtx->Dsk->Owner,
            ScrubCtx->PDiskCtx->Dsk->OwnerRound, part.ChunkIdx, part.Offset, part.Size, NPriRead::HullLow, nullptr);
        msg->BlobId = hugeBlobId;
        ScrubCtx->VCtx->CountScrubCost(*msg);
        Send(ScrubCtx->PDiskCtx->PDiskId, msg.release());
        CurrentState = TStringBuilder() << "reading data from " << part.ToString();
        auto res = WaitForPDiskEvent<NPDisk::TEvChunkReadResult>();
        auto *m = res->Get();
        Y_VERIFY_S(m->Status == NKikimrProto::OK || m->Status == NKikimrProto::CORRUPTED,
            "Status# " << NKikimrProto::EReplyStatus_Name(m->Status));
        return m->Status == NKikimrProto::OK && m->Data.IsReadable() ? std::make_optional(m->Data.ToString()) : std::nullopt;
    }

    template <class TSstIndex>
    bool TScrubCoroImpl<TSstIndex>::IsReadable(const TDiskPart& part, TLogoBlobID hugeBlobId) {
        return Read(part, hugeBlobId).has_value();
    }

    template <class TSstIndex>
    void TScrubCoroImpl<TSstIndex>::Write(const TDiskPart& part, TString data) {
        Y_VERIFY_S(part.ChunkIdx, ScrubCtx->VCtx->VDiskLogPrefix);
        Y_VERIFY_S(part.Size, ScrubCtx->VCtx->VDiskLogPrefix);
        size_t alignedSize = data.size();
        if (const size_t offset = alignedSize % ScrubCtx->PDiskCtx->Dsk->AppendBlockSize) {
            alignedSize += ScrubCtx->PDiskCtx->Dsk->AppendBlockSize - offset;
        }
        auto msg = NActors::MakeEventUnique<NPDisk::TEvChunkWrite>(
            ScrubCtx->PDiskCtx->Dsk->Owner,
            ScrubCtx->PDiskCtx->Dsk->OwnerRound,
            part.ChunkIdx,
            part.Offset,
            MakeIntrusive<NPDisk::TEvChunkWrite::TAlignedParts>(std::move(data), alignedSize),
            nullptr,
            true,
            NPriWrite::HullComp,
            TWriteSource::ScrubWrite,
            true);
        ScrubCtx->VCtx->CountScrubCost(*msg);
        Send(ScrubCtx->PDiskCtx->PDiskId, msg.release());
        CurrentState = TStringBuilder() << "writing index to " << part.ToString();
        auto res = WaitForPDiskEvent<NPDisk::TEvChunkWriteResult>();
        Y_VERIFY_S(res->Get()->Status == NKikimrProto::OK, ScrubCtx->VCtx->VDiskLogPrefix); // FIXME: good logic
    }

#define INSTANTIATE(TSstIndex) \
    template std::optional<TRcBuf> TScrubCoroImpl<TSstIndex>::Read(const TDiskPart& part, TLogoBlobID hugeBlobId); \
    template bool TScrubCoroImpl<TSstIndex>::IsReadable(const TDiskPart& part, TLogoBlobID hugeBlobId); \
    template void TScrubCoroImpl<TSstIndex>::Write(const TDiskPart& part, TString data);
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

} // NKikimr
