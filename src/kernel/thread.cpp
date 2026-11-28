#include "kernel/thread.hpp"
#include <sstream>

namespace nexora::kernel {

Thread::Thread(ThreadId tid, ProcessId pid, std::string_view name)
    : tid_(tid), pid_(pid), name_(name) {
    if (tid == 0) {
        throw KernelException(KernelErrorCategory::InvalidArgument, "ThreadId cannot be 0");
    }
    context_.reset();
}

void Thread::transition_to(ThreadState new_state) {
    if (state_ == new_state) {
        return;
    }

    // Terminated is final
    if (state_ == ThreadState::Terminated) {
        std::ostringstream ss;
        ss << "Cannot transition thread TID=" << tid_ << " from Terminated to " << thread_state_name(new_state);
        throw KernelException(KernelErrorCategory::InvalidStateTransition, ss.str());
    }

    bool valid = false;
    switch (state_) {
        case ThreadState::Created:
            valid = (new_state == ThreadState::Ready || new_state == ThreadState::Terminated);
            break;
        case ThreadState::Ready:
            valid = (new_state == ThreadState::Running || new_state == ThreadState::Blocked ||
                     new_state == ThreadState::Suspended || new_state == ThreadState::Terminated);
            break;
        case ThreadState::Running:
            valid = (new_state == ThreadState::Ready || new_state == ThreadState::Blocked ||
                     new_state == ThreadState::Suspended || new_state == ThreadState::Terminated);
            break;
        case ThreadState::Blocked:
            valid = (new_state == ThreadState::Ready || new_state == ThreadState::Suspended ||
                     new_state == ThreadState::Terminated);
            break;
        case ThreadState::Suspended:
            valid = (new_state == ThreadState::Ready || new_state == ThreadState::Blocked ||
                     new_state == ThreadState::Terminated);
            break;
        case ThreadState::Terminated:
            valid = false;
            break;
    }

    if (!valid) {
        std::ostringstream ss;
        ss << "Invalid thread state transition for TID=" << tid_
           << ": from " << thread_state_name(state_) << " to " << thread_state_name(new_state);
        throw KernelException(KernelErrorCategory::InvalidStateTransition, ss.str());
    }

    state_ = new_state;
}

} // namespace nexora::kernel
