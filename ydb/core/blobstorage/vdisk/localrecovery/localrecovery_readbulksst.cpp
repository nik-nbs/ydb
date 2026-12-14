#include "localrecovery_readbulksst.h"
#include <ydb/core/blobstorage/vdisk/hullop/blobstorage_hullload.h>
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_index_forms.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // TOneDbBulkSstLoader
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex, class TLevelSegment>
    class TOneDbBulkSstLoader : public TActorBootstrapped<TOneDbBulkSstLoader<TSstIndex, TLevelSegment>> {
        using TThis = TOneDbBulkSstLoader<TSstIndex, TLevelSegment>;
        using TAddition = typename TAddBulkSstEssence<TSstIndex>::template TSstAndRecsNum<TLevelSegment>;
        using TEvBulkSstEssenceLoaded = ::NKikimr::TEvBulkSstEssenceLoaded<TSstIndex>;
        using THullSegLoaded = ::NKikimr::THullSegLoaded<TLevelSegment>;
        using TLevelSegmentLoader = ::NKikimr::TLevelSegmentLoader<typename TLevelSegment::TKeyType,
                    typename TLevelSegment::TMemRecType, typename TLevelSegment::TIndex>;

        const TVDiskContextPtr VCtx;
        const TPDiskCtxPtr PDiskCtx;
        TActorId Recipient;
        const ui64 RecoveryLogRecLsn;
        const TString Origin;
        // Index of sst being loaded
        ui32 Index = 0;
        // Final loaded SSTables
        TVector<TAddition> Addition;
        // Active Actors to kill on PoisonPill
        TActiveActors ActiveActors;

        friend class TActorBootstrapped<TThis>;

        void Process(const TActorContext &ctx) {
            if (Index == Addition.size()) {
                Finish(ctx);
            } else {
                auto actor = std::make_unique<TLevelSegmentLoader>(VCtx, PDiskCtx, Addition[Index++].Sst.Get(),
                        ctx.SelfID, Origin);
                auto aid = ctx.Register(actor.release());
                ActiveActors.Insert(aid, __FILE__, __LINE__, ctx, NKikimrServices::BLOBSTORAGE);
            }
        }

        void Bootstrap(const TActorContext &ctx) {
            TThis::Become(&TThis::StateFunc);
            Process(ctx);
        }

        void Finish(const TActorContext &ctx) {
            Y_VERIFY_S(Index == Addition.size(), VCtx->VDiskLogPrefix);
            auto msg = std::make_unique<TEvBulkSstEssenceLoaded>(RecoveryLogRecLsn);
            msg->Essence.Replace(std::move(Addition));
            ctx.Send(Recipient, msg.release());
            TThis::Die(ctx);
        }

        void Handle(typename THullSegLoaded::TPtr &ev, const TActorContext &ctx) {
            ActiveActors.Erase(ev->Sender);
            Process(ctx);
        }

        void HandlePoison(TEvents::TEvPoisonPill::TPtr &ev, const TActorContext &ctx) {
            Y_UNUSED(ev);
            ActiveActors.KillAndClear(ctx);
            TThis::Die(ctx);
        }

        STRICT_STFUNC(StateFunc,
            HTemplFunc(THullSegLoaded, Handle)
            HFunc(TEvents::TEvPoisonPill, HandlePoison)
        )

    public:
        static constexpr NKikimrServices::TActivity::EType ActorActivityType() {
            return NKikimrServices::TActivity::BS_DB_LOCAL_RECOVERY;
        }

        TOneDbBulkSstLoader(
                const TVDiskContextPtr &vctx,
                const TPDiskCtxPtr &pdiskCtx,
                const google::protobuf::RepeatedPtrField<
                    NKikimrVDiskData::TAddBulkSstRecoveryLogRec_TSstAndRecsNum> &proto,
                const TActorId &recipient,
                const ui64 recoveryLogRecLsn,
                const TString &origin)
            : TActorBootstrapped<TThis>()
            , VCtx(vctx)
            , PDiskCtx(pdiskCtx)
            , Recipient(recipient)
            , RecoveryLogRecLsn(recoveryLogRecLsn)
            , Origin(origin)
        {
            for (const auto &x : proto) {
                auto sst = MakeIntrusive<TLevelSegment>(VCtx, x.GetSst());
                Y_VERIFY_S(!sst->GetEntryPoint().Empty(), VCtx->VDiskLogPrefix);
                const ui32 recsNum = x.GetRecsNum();
                Addition.emplace_back(std::move(sst), recsNum);
            }
        }
    };

    ////////////////////////////////////////////////////////////////////////////
    // TBulkSstLoader
    // Load SSTables from the corresponding recovery log record into memory
    // before applying them to THull
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    class TBulkSstLoader : public TActorBootstrapped<TBulkSstLoader<TSstIndex>> {
        using TThis = TBulkSstLoader<TSstIndex>;
        using TEvBulkSstEssenceLoaded = ::NKikimr::TEvBulkSstEssenceLoaded<TSstIndex>;

        const TVDiskContextPtr VCtx;
        const TPDiskCtxPtr PDiskCtx;
        // Recovery Log Record
        NKikimrVDiskData::TAddBulkSstRecoveryLogRec Proto;
        // Reply to Recipient
        TActorId Recipient;
        // We handle recovery log record with this lsn
        const ui64 RecoveryLogRecLsn;
        // Number of databases/actors run
        ui32 RunActors = 0;
        // Result
        TAddBulkSstEssence<TSstIndex> Essence;
        // Active Actors to kill on PoisonPill
        TActiveActors ActiveActors;
        // Load or not specific database Sst
        const bool LoadLogoBlobs;
        const bool LoadBlocks;
        const bool LoadBarriers;

        friend class TActorBootstrapped<TThis>;

        void Bootstrap(const TActorContext &ctx) {
            // Mark PDisk operations with this string
            const TString origin = "BulkSstLoader";
            if (Proto.LogoBlobsAdditionsSize() && LoadLogoBlobs) {
                using TLoader = TOneDbBulkSstLoader<TSstIndex, TLogoBlobsSst<TSstIndex>>;
                auto actor = std::make_unique<TLoader>(VCtx, PDiskCtx, *Proto.MutableLogoBlobsAdditions(),
                        ctx.SelfID, RecoveryLogRecLsn, origin);
                auto aid = ctx.Register(actor.release());
                ActiveActors.Insert(aid, __FILE__, __LINE__, ctx, NKikimrServices::BLOBSTORAGE);
                ++RunActors;
            }
            if (Proto.BlocksAdditionsSize() && LoadBlocks) {
                using TLoader = TOneDbBulkSstLoader<TSstIndex, TBlocksSst>;
                auto actor = std::make_unique<TLoader>(VCtx, PDiskCtx, *Proto.MutableBlocksAdditions(),
                        ctx.SelfID, RecoveryLogRecLsn, origin);
                auto aid = ctx.Register(actor.release());
                ActiveActors.Insert(aid, __FILE__, __LINE__, ctx, NKikimrServices::BLOBSTORAGE);
                ++RunActors;
            }
            if (Proto.BarriersAdditionsSize() && LoadBarriers) {
                using TLoader = TOneDbBulkSstLoader<TSstIndex, TBarriersSst>;
                auto actor = std::make_unique<TLoader>(VCtx, PDiskCtx, *Proto.MutableBarriersAdditions(),
                        ctx.SelfID, RecoveryLogRecLsn, origin);
                auto aid = ctx.Register(actor.release());
                ActiveActors.Insert(aid, __FILE__, __LINE__, ctx, NKikimrServices::BLOBSTORAGE);
                ++RunActors;
            }
            Y_VERIFY_S(RunActors, VCtx->VDiskLogPrefix);
            TThis::Become(&TThis::StateFunc);
        }

        void Handle(typename TEvBulkSstEssenceLoaded::TPtr &ev, const TActorContext &ctx) {
            ActiveActors.Erase(ev->Sender);
            Y_VERIFY_S(RecoveryLogRecLsn == ev->Get()->RecoveryLogRecLsn, VCtx->VDiskLogPrefix);
            Essence.DestructiveMerge(std::move(ev->Get()->Essence));
            --RunActors;
            if (RunActors == 0) {
                Finish(ctx);
            }
        }

        void Finish(const TActorContext &ctx) {
            auto msg = std::make_unique<TEvBulkSstEssenceLoaded>(std::move(Essence), RecoveryLogRecLsn);
            ctx.Send(Recipient, msg.release());
            TThis::Die(ctx);
        }

        void HandlePoison(TEvents::TEvPoisonPill::TPtr &ev, const TActorContext &ctx) {
            Y_UNUSED(ev);
            ActiveActors.KillAndClear(ctx);
            TThis::Die(ctx);
        }

        STRICT_STFUNC(StateFunc,
            HTemplFunc(TEvBulkSstEssenceLoaded, Handle)
            HFunc(TEvents::TEvPoisonPill, HandlePoison)
        )

    public:
        static constexpr NKikimrServices::TActivity::EType ActorActivityType() {
            return NKikimrServices::TActivity::BS_DB_LOCAL_RECOVERY;
        }

        TBulkSstLoader(
                const TVDiskContextPtr &vctx,
                const TPDiskCtxPtr &pdiskCtx,
                const NKikimrVDiskData::TAddBulkSstRecoveryLogRec &proto,
                const TActorId &recipient,
                const ui64 recoveryLogRecLsn,
                bool loadLogoBlobs,
                bool loadBlocks,
                bool loadBarriers)
            : TActorBootstrapped<TThis>()
            , VCtx(vctx)
            , PDiskCtx(pdiskCtx)
            , Proto(proto)
            , Recipient(recipient)
            , RecoveryLogRecLsn(recoveryLogRecLsn)
            , LoadLogoBlobs(loadLogoBlobs)
            , LoadBlocks(loadBlocks)
            , LoadBarriers(loadBarriers)
        {}
    };

    ////////////////////////////////////////////////////////////////////////////
    // CreateBulkSstLoaderActor
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    IActor *CreateBulkSstLoaderActor(
            const TVDiskContextPtr &vctx,
            const TPDiskCtxPtr &pdiskCtx,
            const NKikimrVDiskData::TAddBulkSstRecoveryLogRec &proto,
            const TActorId &recipient,
            const ui64 recoveryLogRecLsn,
            bool loadLogoBlobs,
            bool loadBlocks,
            bool loadBarriers) {
        return new TBulkSstLoader<TSstIndex>(vctx, pdiskCtx, proto, recipient,
                recoveryLogRecLsn, loadLogoBlobs, loadBlocks, loadBarriers);
    }

#define INSTANTIATE(TSstIndex) \
    template IActor *CreateBulkSstLoaderActor<TSstIndex>(const TVDiskContextPtr&, const TPDiskCtxPtr&, \
        const NKikimrVDiskData::TAddBulkSstRecoveryLogRec&, const TActorId&, const ui64, bool, bool, bool);
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE
} // NKikimr
