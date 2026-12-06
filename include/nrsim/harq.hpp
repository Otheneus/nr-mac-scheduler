#pragma once
// HARQ entity for all UEs of a cell: N stop-and-wait processes per UE, up to max_tx
// transmissions, chase combining (SINR sum) or IR approximation (mutual-info sum).
// Struct-of-arrays, index = u * n_proc + pid. Header-only.
#include <cmath>
#include <cstdint>
#include <vector>

namespace nrsim {

class HarqPool {
public:
    enum class State : uint8_t { Free = 0, InFlight = 1, RetxPending = 2 };
    enum class Feedback : uint8_t { Ack, NackRetx, NackDrop };

    HarqPool(int n_ue, int n_proc, int max_tx, bool ir)
        : n_proc_(n_proc), max_tx_(max_tx), ir_(ir) {
        const size_t n = size_t(n_ue) * n_proc;
        state_.assign(n, State::Free);
        tx_.assign(n, 0);
        mcs_.assign(n, 0);
        limited_.assign(n, 0);
        nprb_.assign(n, 0);
        tbs_.assign(n, 0);
        payload_.assign(n, 0);
        acc_.assign(n, 0.0);
        shannon_.assign(n, 0.0);
        decoded_.assign(n, 0);
        free_.assign(n_ue, n_proc);
    }

    int n_proc() const { return n_proc_; }
    int max_tx() const { return max_tx_; }
    int free_count(int u) const { return free_[u]; }

    // Reserve a free process for a new TB. Returns pid or -1.
    int alloc(int u) {
        if (free_[u] == 0) return -1;
        for (int p = 0; p < n_proc_; ++p) {
            const size_t i = idx(u, p);
            if (state_[i] == State::Free) {
                state_[i] = State::InFlight;
                tx_[i] = 0;
                acc_[i] = 0.0;
                shannon_[i] = 0.0;
                --free_[u];
                return p;
            }
        }
        return -1;
    }

    void set_tb(int u, int p, uint8_t mcs, uint16_t nprb, uint32_t tbs, uint32_t payload_bytes,
                bool limited) {
        const size_t i = idx(u, p);
        mcs_[i] = mcs;
        nprb_[i] = nprb;
        tbs_[i] = tbs;
        payload_[i] = payload_bytes;
        limited_[i] = limited ? 1 : 0;
    }

    // One (re)transmission with effective SINR `sinr_lin`; returns the combined SINR the
    // decoder sees after soft combining with earlier attempts.
    double transmit(int u, int p, double sinr_lin, double shannon_bits) {
        const size_t i = idx(u, p);
        state_[i] = State::InFlight;
        ++tx_[i];
        shannon_[i] += shannon_bits;
        if (ir_) {
            acc_[i] += std::log2(1.0 + sinr_lin);
            return std::exp2(acc_[i]) - 1.0;
        }
        acc_[i] += sinr_lin;
        return acc_[i];
    }

    void set_decoded(int u, int p, bool ok) { decoded_[idx(u, p)] = ok ? 1 : 0; }
    bool decoded(int u, int p) const { return decoded_[idx(u, p)] != 0; }

    // HARQ-ACK arrives for (u, p): free on ACK or after the last attempt, else retx.
    Feedback feedback(int u, int p) {
        const size_t i = idx(u, p);
        if (decoded_[i]) {
            release(u, i);
            return Feedback::Ack;
        }
        if (tx_[i] >= max_tx_) {
            release(u, i);
            return Feedback::NackDrop;
        }
        state_[i] = State::RetxPending;
        return Feedback::NackRetx;
    }

    State state(int u, int p) const { return state_[idx(u, p)]; }
    int tx_count(int u, int p) const { return tx_[idx(u, p)]; }
    uint8_t mcs(int u, int p) const { return mcs_[idx(u, p)]; }
    bool limited(int u, int p) const { return limited_[idx(u, p)] != 0; }
    uint16_t n_prb(int u, int p) const { return nprb_[idx(u, p)]; }
    uint32_t tbs(int u, int p) const { return tbs_[idx(u, p)]; }
    uint32_t payload(int u, int p) const { return payload_[idx(u, p)]; }
    double shannon_bits(int u, int p) const { return shannon_[idx(u, p)]; }

    uint64_t open_count() const {
        uint64_t n = 0;
        for (auto st : state_) n += st != State::Free;
        return n;
    }

    // Bytes held in processes that are not free (in flight or waiting for retx).
    uint64_t bytes_in_flight() const {
        uint64_t b = 0;
        for (size_t i = 0; i < state_.size(); ++i)
            if (state_[i] != State::Free) b += payload_[i];
        return b;
    }

private:
    size_t idx(int u, int p) const { return size_t(u) * n_proc_ + p; }
    void release(int u, size_t i) {
        state_[i] = State::Free;
        ++free_[u];
    }

    int n_proc_, max_tx_;
    bool ir_;
    std::vector<State> state_;
    std::vector<uint8_t> tx_, mcs_, limited_, decoded_;
    std::vector<uint16_t> nprb_;
    std::vector<uint32_t> tbs_, payload_;
    std::vector<double> acc_, shannon_;
    std::vector<int> free_;
};

}  // namespace nrsim
