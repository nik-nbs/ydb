#pragma once

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // The in-memory SST index form is a template parameter of every hull type that holds SSTs.
    //
    // Blocks and barriers have one form, the flat array, and it is the default. LogoBlobs have several
    // (hullds_sst_twolevel.h, hullds_sst_packed.h) and no default: a VDisk is instantiated with one of them
    // (see hullds_sst_index_forms.h), and every LogoBlob type has to name it.
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TKey, class TMemRec>
    struct TSstIndexTraits;

    template <class TKey, class TMemRec>
    using TDefaultSstIndex = typename TSstIndexTraits<TKey, TMemRec>::TIndex;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TLevelSegment;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TOrderedLevelSegments;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TUnorderedLevelSegments;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TLevel0;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TSortedLevel;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    struct TLevelSlice;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    class TLevelSliceSnapshot;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    class TLevelIndex;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    class TLevelIndexSnapshot;

    template <class TKey, class TMemRec, class TSstIndex = TDefaultSstIndex<TKey, TMemRec>>
    class TLeveledSsts;

} // NKikimr
