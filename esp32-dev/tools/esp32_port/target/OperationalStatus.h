#pragma once
#include "TaskLaunch.h"
namespace gaggia::target {
enum class EnrollmentState:uint8_t {Off,WaitingForLink,Deriving,Configured,Failed};
enum class EnrollmentFailure:uint8_t {None,InvalidInput,Unavailable,Certificate,Radio,Permission,Clock,LinkTimeout,LinkChanged,EntropyOrKdf,KdfTimeout,Install};
// Secret-free coherent network status, one writer and arbitrary readers.
struct EnrollmentStatus {EnrollmentState state=EnrollmentState::Off;EnrollmentFailure failure=EnrollmentFailure::None;bool allowed=false,serving=false;};
class EnrollmentPublication {
public:
    void publish(EnrollmentStatus s){bits_.store(uint32_t(s.state)|(uint32_t(s.failure)<<8)|(uint32_t(s.allowed)<<16)|(uint32_t(s.serving)<<17),std::memory_order_release);}
    EnrollmentStatus snapshot()const{const auto b=bits_.load(std::memory_order_acquire);return {EnrollmentState(b&255),EnrollmentFailure((b>>8)&255),bool(b&(1u<<16)),bool(b&(1u<<17))};}
private:std::atomic<uint32_t> bits_{0};
};
enum class DurabilityState:uint8_t {Unavailable,NoRecord,Matches,Changed,Uncertain};
struct StorageStatus {DurabilityState profiles=DurabilityState::Unavailable,settings=DurabilityState::Unavailable;};
// A diagnostic snapshot, not a health verdict or output permit.
struct OperationalStatus {LaunchState launch=LaunchState::Dormant;TaskHealthSnapshot tasks{};EnrollmentStatus network{};StorageStatus storage{};};
}
