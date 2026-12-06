#include <gtest/gtest.h>

#include <cmath>

#include "nrsim/harq.hpp"

using namespace nrsim;

TEST(Harq, NackLeadsToRetxUntilMaxThenDrop) {
    HarqPool h(2, 16, 4, false);
    const int p = h.alloc(0);
    ASSERT_GE(p, 0);
    EXPECT_EQ(h.free_count(0), 15);
    h.set_tb(0, p, 5, 20, 2000, 250, false);
    for (int tx = 1; tx <= 4; ++tx) {
        h.transmit(0, p, 0.5, 100.0);
        h.set_decoded(0, p, false);
        EXPECT_EQ(h.tx_count(0, p), tx);
        const auto fb = h.feedback(0, p);
        if (tx < 4) {
            EXPECT_EQ(fb, HarqPool::Feedback::NackRetx);
            EXPECT_EQ(h.state(0, p), HarqPool::State::RetxPending);
            EXPECT_EQ(h.free_count(0), 15);  // still held
        } else {
            EXPECT_EQ(fb, HarqPool::Feedback::NackDrop);
            EXPECT_EQ(h.state(0, p), HarqPool::State::Free);
            EXPECT_EQ(h.free_count(0), 16);
        }
    }
    EXPECT_EQ(h.free_count(1), 16);  // other UE untouched
}

TEST(Harq, AckOnRetxFreesProcess) {
    HarqPool h(1, 16, 4, false);
    const int p = h.alloc(0);
    h.set_tb(0, p, 3, 10, 1000, 125, false);
    h.transmit(0, p, 0.5, 50.0);
    h.set_decoded(0, p, false);
    EXPECT_EQ(h.feedback(0, p), HarqPool::Feedback::NackRetx);
    h.transmit(0, p, 0.5, 50.0);
    h.set_decoded(0, p, true);
    EXPECT_EQ(h.feedback(0, p), HarqPool::Feedback::Ack);
    EXPECT_EQ(h.payload(0, p), 125u);  // payload is reported once, on the ACK
    EXPECT_EQ(h.free_count(0), 16);
    EXPECT_EQ(h.bytes_in_flight(), 0u);
}

TEST(Harq, ChaseCombiningAddsSinr) {
    HarqPool h(1, 16, 4, false);
    const int p = h.alloc(0);
    EXPECT_DOUBLE_EQ(h.transmit(0, p, 1.0, 0), 1.0);
    EXPECT_DOUBLE_EQ(h.transmit(0, p, 2.0, 0), 3.0);
}

TEST(Harq, IrCombiningAddsMutualInformation) {
    HarqPool h(1, 16, 4, true);
    const int p = h.alloc(0);
    EXPECT_NEAR(h.transmit(0, p, 1.0, 0), 1.0, 1e-12);       // log2(2) = 1 bit -> sinr 1
    EXPECT_NEAR(h.transmit(0, p, 1.0, 0), 3.0, 1e-12);       // 2 bits -> sinr 3
    // IR gain is at least chase gain for equal SINRs
    HarqPool c(1, 16, 4, false);
    const int q = c.alloc(0);
    c.transmit(0, q, 1.0, 0);
    EXPECT_GE(3.0, c.transmit(0, q, 1.0, 0));
}

TEST(Harq, ProcessesRunOut) {
    HarqPool h(1, 16, 4, false);
    for (int i = 0; i < 16; ++i) ASSERT_GE(h.alloc(0), 0);
    EXPECT_EQ(h.alloc(0), -1);
    EXPECT_EQ(h.free_count(0), 0);
    EXPECT_EQ(h.open_count(), 16u);
}
