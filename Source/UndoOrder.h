#pragma once
#include <vector>
#include <algorithm>

// Undo in the order things were done (0.3.264). The pattern editor, the lane view, the session view and the mixer each keep their own steps; this list says whose
// step came when, so Ctrl+Z takes back the latest change wherever it was made, and Ctrl+Y brings the changes back in the opposite order. Message thread only.
namespace tk::undoorder
{
inline std::vector<const void*>& done() { static std::vector<const void*> v; return v; }
inline std::vector<const void*>& undoneList() { static std::vector<const void*> v; return v; }
inline void note (const void* owner)   // a new step
{
    auto& d = done();
    d.push_back (owner); undoneList().clear();
    if (d.size() > 2000) d.erase (d.begin(), d.begin() + 1000);
}
inline void take (std::vector<const void*>& from, std::vector<const void*>& to, const void* owner)
{
    for (size_t i = from.size(); i-- > 0;) if (from[i] == owner) { from.erase (from.begin() + (long long) i); break; }
    to.push_back (owner);
}
inline void undone (const void* owner) { take (done(), undoneList(), owner); }
inline void redone (const void* owner) { take (undoneList(), done(), owner); }
inline void forget (const void* owner)   // its latest step was dropped without being undone
{
    auto& d = done();
    for (size_t i = d.size(); i-- > 0;) if (d[i] == owner) { d.erase (d.begin() + (long long) i); return; }
}
// 0.3.266: the steps of the views are pictures of patterns with their tracks in the order of that moment. After the tracks were put in another order (the owner named here)
// a view may only take back what came later: the older steps wait until that change is taken back itself.
inline const void*& trackOwner() { static const void* o = nullptr; return o; }
inline bool mine (const void* owner, bool redo)
{
    auto& v = redo ? undoneList() : done();
    for (size_t i = v.size(); i-- > 0;) { if (v[i] == owner) return true; if (v[i] == trackOwner() && v[i] != nullptr) return false; }
    return true;
}
inline void clear() { done().clear(); undoneList().clear(); }
// whose step is the next one to take back / bring back (able: has it any?); null: nobody's
template <class Able> const void* next (bool redo, Able able)
{
    auto& v = redo ? undoneList() : done();
    while (! v.empty()) { if (able (v.back())) return v.back(); v.pop_back(); }
    return nullptr;
}
}
