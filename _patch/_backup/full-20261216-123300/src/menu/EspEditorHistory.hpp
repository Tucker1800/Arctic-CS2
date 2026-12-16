#pragma once
#include "src/menu/EspLayout.hpp"
#include <array>
#include <vector>

namespace esp_editor {
inline bool Equal(const esp_layout::Layout& a,const esp_layout::Layout& b) {
    for(int i=0;i<esp_layout::Count;++i)
        if(a[i].x!=b[i].x || a[i].y!=b[i].y ||
           a[i].scale!=b[i].scale || a[i].edge!=b[i].edge)return false;
    return true;
}
class History {
    std::vector<esp_layout::Layout> undo_, redo_;
    static constexpr size_t limit_=32;
public:
    void Record(const esp_layout::Layout& previous,const esp_layout::Layout& current) {
        if(Equal(previous,current))return;
        if(undo_.empty() || !Equal(undo_.back(),previous)) {
            if(undo_.size()>=limit_)undo_.erase(undo_.begin());
            undo_.push_back(previous);
        }
        redo_.clear();
    }
    bool CanUndo() const {return !undo_.empty();}
    bool CanRedo() const {return !redo_.empty();}
    bool Undo(esp_layout::Layout& current) {
        if(undo_.empty())return false;
        redo_.push_back(current);
        current=undo_.back();undo_.pop_back();return true;
    }
    bool Redo(esp_layout::Layout& current) {
        if(redo_.empty())return false;
        undo_.push_back(current);
        current=redo_.back();redo_.pop_back();return true;
    }
    void Clear() {undo_.clear();redo_.clear();}
};
inline esp_layout::Layout PresetMinimal() {
    esp_layout::Layout result{};
    result[esp_layout::Name].edge=esp_layout::Top;
    result[esp_layout::Health].edge=esp_layout::Left;
    result[esp_layout::Armor].edge=esp_layout::Right;
    result[esp_layout::Details].edge=esp_layout::Bottom;
    return result;
}
inline esp_layout::Layout PresetCompact() {
    auto result=PresetMinimal();
    result[esp_layout::Name].scale=.85f;
    result[esp_layout::Details].scale=.85f;
    result[esp_layout::Health].scale=.9f;
    result[esp_layout::Armor].scale=.9f;
    return result;
}
} // namespace esp_editor
