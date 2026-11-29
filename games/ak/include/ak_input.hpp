#pragma once
#include "touch_state.hpp"
#include <mutex>

namespace touchui::ak {
// Reuse the independently tested 68-byte Unity touch model. All coordinates
// entering this class are normalized client coordinates with a top-left origin.
class Input {
    std::mutex mutex_;
    touch::State state_;
    touch::Snapshot snapshot_;
    std::vector<uint64_t> active_;
    int source_{};
    uint64_t source_time_{},previous_frame_time_{},mouse_until_{};
    int64_t frame_=-1;
    int tail_frames_{};
    bool bridge_{};
public:
    bool record(int source,uint32_t id,touch::Vec2 position,bool down,bool up,bool canceled,uint64_t now) {
        std::lock_guard lock(mutex_);
        if(source!=source_) {
            if(!down||!active_.empty()||(source_&&now-source_time_<250))return false;
            source_=source;
        }
        source_time_=now;
        mouse_until_=now+100;
        const uint64_t key=(static_cast<uint64_t>(source)<<32)|id;
        if(down) {
            if(std::find(active_.begin(),active_.end(),key)==active_.end())active_.push_back(key);
            state_.down(key,position);
        } else state_.move(key,position);
        if(up||canceled) {
            state_.up(key,position,canceled);std::erase(active_,key);
        }
        return true;
    }
    void cancel() {
        std::lock_guard lock(mutex_);state_.cancel_all();active_.clear();
    }
    touch::Snapshot snapshot(int64_t frame,int width,int height,uint64_t now,bool& bridged) {
        std::lock_guard lock(mutex_);
        if(frame!=frame_&&width>0&&height>0) {
            const float dt=previous_frame_time_?
                std::clamp(static_cast<float>(now-previous_frame_time_)/1000.f,.000001f,.25f):1.f/60;
            frame_=frame;previous_frame_time_=now;
            snapshot_=state_.begin_frame(frame,width,height,dt);
            if(snapshot_.count)tail_frames_=2;
            bridge_=snapshot_.count>0||tail_frames_>0;
            if(!snapshot_.count&&tail_frames_>0)--tail_frames_;
        }
        bridged=bridge_;return snapshot_;
    }
    bool suppress_promoted_mouse(uint64_t extra,uint64_t now) {
        // MI_WP_SIGNATURE plus the touch bit. Pen and real mouse stay native.
        if((extra&0xffffff00u)!=0xff515700u||(extra&0x80u)==0)return false;
        std::lock_guard lock(mutex_);
        return state_.has_contacts()||now<mouse_until_;
    }
};
}
