#include "hullds_sstvec_it.h"

namespace NKikimr {

    template struct TOrderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TSplitLogoBlobSstIndex>;
    template struct TOrderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TStepLowLogoBlobSstIndex>;
    template struct TOrderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template struct TOrderedLevelSegments<TKeyBarrier, TMemRecBarrier>;
    template struct TOrderedLevelSegments<TKeyBlock, TMemRecBlock>;

    template struct TUnorderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TSplitLogoBlobSstIndex>;
    template struct TUnorderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TStepLowLogoBlobSstIndex>;
    template struct TUnorderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template struct TUnorderedLevelSegments<TKeyBarrier, TMemRecBarrier>;
    template struct TUnorderedLevelSegments<TKeyBlock, TMemRecBlock>;

} // NKikimr
