/*
 * Copyright 2025 NIBE AB
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
/**
 * @file
 * @brief Unit tests of the write, close and receive of the native Websocket, without a network: written frames stay
 *        in the write queue, which the connection thread would send, and received frames come from a fake socket
 */
#include "src/ship/websocket/native/websocket_native.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "mocks/common/eebus_socket/eebus_socket_mock.h"
#include "src/ship/websocket/websocket_write_queue.h"
#include "tests/unit_tests/memory_leak.inc"

// The TLS functions are not used by what is tested here
extern "C" {

int TlsSha1(const uint8_t*, size_t, uint8_t[20]) {
  return -1;
}

int TlsBase64Encode(char*, size_t, size_t*, const uint8_t*, size_t) {
  return -1;
}

int TlsRandom(uint8_t*, size_t) {
  return -1;
}

EebusSocketObject*
TlsConnect(EebusSocketObject*, const TlsCertificateObject*, bool, TlsPeerCallback, void*, const volatile bool*) {
  return nullptr;
}

}  // extern "C"

namespace {

using ::testing::_;
using ::testing::AnyNumber;
using ::testing::AtLeast;
using ::testing::Invoke;
using ::testing::Return;

constexpr uint8_t kBinaryFrame = 0x82;  // FIN and the opcode of a binary frame
constexpr uint8_t kCloseFrame  = 0x88;  // FIN and the opcode of a close frame

class WebsocketNativeWriteTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // The server role does not mask, so no random numbers are needed
    ASSERT_EQ(WebsocketNativeConstruct(&ws_, true, nullptr, nullptr), kEebusErrorOk);
    ws_.is_ready = true;
  }

  void TearDown() override {
    WebsocketNativeDestruct(WEBSOCKET_OBJECT(&ws_));

    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  // The first byte of every frame in the write queue, in the order they would be sent
  std::vector<uint8_t> DrainQueue() {
    std::vector<uint8_t> first_bytes;
    WebsocketWriteMessage msg;
    while (WebsocketWriteQueueReceive(ws_.wr_queue, &msg)) {
      first_bytes.push_back(msg.data[0]);
      EEBUS_FREE(msg.data);
    }

    return first_bytes;
  }

  int32_t Write(const char* text) {
    return WebsocketNativeWrite(WEBSOCKET_OBJECT(&ws_), reinterpret_cast<const uint8_t*>(text), strlen(text));
  }

  void Close() {
    WebsocketNativeClose(WEBSOCKET_OBJECT(&ws_), 1000, "");
  }

  WebsocketNative ws_{};
};

TEST_F(WebsocketNativeWriteTest, QueuesAWriteAsOneBinaryFrame) {
  EXPECT_EQ(Write("hello"), 5);
  EXPECT_EQ(DrainQueue(), (std::vector<uint8_t>{kBinaryFrame}));
}

TEST_F(WebsocketNativeWriteTest, KeepsPeerIdentityAfterTlsCallbackReturns) {
  const auto* identity = WebsocketGetStoredPeerIdentity(WEBSOCKET_OBJECT(&ws_));
  ASSERT_NE(identity, nullptr);
  EXPECT_EQ(identity->ski, nullptr);
  EXPECT_EQ(identity->fingerprint, nullptr);

  char ski[]         = "0123456789abcdef0123456789abcdef01234567";
  char fingerprint[] = "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";
  WebsocketNativeStorePeerIdentity(&ws_, ski, fingerprint);
  ski[0]         = '\0';
  fingerprint[0] = '\0';

  EXPECT_STREQ(identity->ski, "0123456789abcdef0123456789abcdef01234567");
  EXPECT_STREQ(identity->fingerprint, "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF");
}

TEST_F(WebsocketNativeWriteTest, RefusesAWriteAfterTheClose) {
  EXPECT_EQ(Write("before"), 6);
  Close();
  EXPECT_EQ(Write("after"), 0);

  // The data frame, then the close frame, and nothing behind it
  EXPECT_EQ(DrainQueue(), (std::vector<uint8_t>{kBinaryFrame, kCloseFrame}));
}

// One masked frame as a client sends it. The mask key is 0, so the payload is the same on the wire.
std::vector<uint8_t> MaskedFrame(uint8_t first_byte, const std::string& payload) {
  std::vector<uint8_t> frame = {first_byte, static_cast<uint8_t>(0x80 | payload.size()), 0, 0, 0, 0};
  frame.insert(frame.end(), payload.begin(), payload.end());
  return frame;
}

constexpr uint8_t kTextFrame        = 0x81;  // FIN and the opcode of a text frame
constexpr uint8_t kTextFirstFrame   = 0x01;  // The opcode of a text frame, not the last one of its message
constexpr uint8_t kContinuationLast = 0x80;  // FIN and the opcode of a continuation frame

// The server role receives frames from a mock socket. The receive loop runs on the calling thread until the input ends.
class WebsocketNativeReceiveTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_EQ(WebsocketNativeConstruct(&ws_, true, OnEvent, this), kEebusErrorOk);

    socket_ = EebusSocketMockCreate();
    ASSERT_NE(socket_, nullptr);

    // What the connection does with a socket besides reading from it does not matter here
    EebusSocketGMock& gmock = *socket_->gmock;
    EXPECT_CALL(gmock, SocketWait(_, _, _)).WillRepeatedly(Return(1));
    EXPECT_CALL(gmock, SocketSend(_, _, _)).WillRepeatedly(Invoke([](EebusSocketObject*, const uint8_t*, size_t len) {
      return static_cast<int>(len);
    }));
    EXPECT_CALL(gmock, SocketShutdown(_)).Times(AnyNumber());
    EXPECT_CALL(gmock, SocketClose(_)).Times(AnyNumber());
    EXPECT_CALL(gmock, Destruct(_)).Times(1);

    // The connection owns the socket from here on and deletes it
    WebsocketNativeSetSocket(&ws_, EEBUS_SOCKET_OBJECT(socket_));
  }

  void TearDown() override {
    WebsocketNativeDestruct(WEBSOCKET_OBJECT(&ws_));

    EXPECT_EQ(heap_used, 0);
    CheckForMemoryLeaks();
  }

  // The frames of the peer, one after the other, then the end of the connection
  void Receive(const std::vector<std::vector<uint8_t>>& frames) {
    for (const std::vector<uint8_t>& frame : frames) {
      input_.insert(input_.end(), frame.begin(), frame.end());
    }

    EebusSocketGMock& gmock = *socket_->gmock;

    // Activating the connection makes the socket non-blocking, then the loop reads until the input ends
    EXPECT_CALL(gmock, SocketSetNonblock(_)).WillOnce(Return(0));
    EXPECT_CALL(gmock, SocketRecv(_, _, _)).WillRepeatedly(Invoke([this](EebusSocketObject*, uint8_t* buf, size_t len) {
      // 0 once everything is served: the peer closed the connection
      const size_t n = std::min(len, input_.size() - input_pos_);
      memcpy(buf, input_.data() + input_pos_, n);
      input_pos_ += n;
      return static_cast<int>(n);
    }));

    ASSERT_EQ(WebsocketNativeActivate(&ws_), 0);
    WebsocketNativeRecvLoop(&ws_);
  }

  static void OnEvent(WebsocketCallbackType type, const void* in, size_t size, void* ctx) {
    WebsocketNativeReceiveTest* const test = static_cast<WebsocketNativeReceiveTest*>(ctx);
    const std::string text(static_cast<const char*>(in != nullptr ? in : ""), size);
    if (type == kWebsocketCallbackTypeRead) {
      test->messages_.push_back(text);
    } else if (type == kWebsocketCallbackTypeError) {
      test->errors_.push_back(text);
    }
  }

  WebsocketNative ws_{};
  EebusSocketMock* socket_ = nullptr;
  std::vector<uint8_t> input_;
  size_t input_pos_ = 0;
  std::vector<std::string> messages_;
  std::vector<std::string> errors_;
};

TEST_F(WebsocketNativeReceiveTest, ABinaryFrameIsDeliveredAsAMessage) {
  Receive({MaskedFrame(kBinaryFrame, "hello")});

  EXPECT_EQ(messages_, (std::vector<std::string>{"hello"}));
  EXPECT_TRUE(errors_.empty());
}

TEST_F(WebsocketNativeReceiveTest, ATextFrameIsAProtocolViolationAndNotDelivered) {
  Receive({MaskedFrame(kTextFrame, "hello")});

  EXPECT_TRUE(messages_.empty());
  EXPECT_EQ(errors_, (std::vector<std::string>{"Websocket protocol violation"}));
}

TEST_F(WebsocketNativeReceiveTest, TheSocketIsClosedAfterATextFrame) {
  EXPECT_CALL(*socket_->gmock, SocketClose(_)).Times(AtLeast(1));

  Receive({MaskedFrame(kTextFrame, "hello")});
}

TEST_F(WebsocketNativeReceiveTest, ATextFrameEndsTheReceivingAfterTheBinaryFramesBeforeIt) {
  Receive({MaskedFrame(kBinaryFrame, "one"), MaskedFrame(kTextFrame, "two"), MaskedFrame(kBinaryFrame, "three")});

  EXPECT_EQ(messages_, (std::vector<std::string>{"one"}));
  EXPECT_EQ(errors_, (std::vector<std::string>{"Websocket protocol violation"}));
}

TEST_F(WebsocketNativeReceiveTest, AFragmentedMessageThatStartsAsTextIsNotDelivered) {
  Receive({MaskedFrame(kTextFirstFrame, "ab"), MaskedFrame(kContinuationLast, "c")});

  EXPECT_TRUE(messages_.empty());
  EXPECT_EQ(errors_, (std::vector<std::string>{"Websocket protocol violation"}));
}

TEST_F(WebsocketNativeReceiveTest, AFragmentedBinaryMessageIsDeliveredWhole) {
  Receive({MaskedFrame(0x02, "ab"), MaskedFrame(kContinuationLast, "c")});

  EXPECT_EQ(messages_, (std::vector<std::string>{"abc"}));
  EXPECT_TRUE(errors_.empty());
}

// Holds the threads of a round back until all of them are started, then lets them go at the same moment
class StartGate {
 public:
  void Wait() {
    std::unique_lock lock{mutex_};
    cond_.wait(lock, [this] { return is_open_; });
  }

  void Open() {
    {
      std::lock_guard lock{mutex_};
      is_open_ = true;
    }

    cond_.notify_all();
  }

 private:
  std::mutex mutex_;
  std::condition_variable cond_;
  bool is_open_{false};
};

// A thread that empties the queue as the connection thread does and records the first byte of every frame, in the order
// the queue gave them out, until the writers are done and nothing is left
std::thread
StartDrain(WebsocketNative& ws, StartGate& gate, const std::atomic<bool>& writers_done, std::vector<uint8_t>& sent) {
  return std::thread([&] {
    gate.Wait();

    WebsocketWriteMessage msg;
    while (true) {
      if (WebsocketWriteQueueReceive(ws.wr_queue, &msg)) {
        sent.push_back(msg.data[0]);
        EEBUS_FREE(msg.data);
      } else if (writers_done) {
        break;
      } else {
        std::this_thread::yield();
      }
    }
  });
}

// Threads that write as the SHIP layer does, until a write is refused because the connection is closed
std::vector<std::thread> StartWriters(WebsocketNative& ws, StartGate& gate, int count) {
  std::vector<std::thread> writers;
  for (int i = 0; i < count; i++) {
    writers.emplace_back([&] {
      gate.Wait();

      const uint8_t data[] = {1, 2, 3};
      while (WebsocketNativeWrite(WEBSOCKET_OBJECT(&ws), data, sizeof(data)) != 0) {
        std::this_thread::yield();
      }
    });
  }

  return writers;
}

// One round: writers, the thread that empties the queue and a close, all at once. Returns the first byte of every frame
// in the order the queue gave them out, that is the order in which they would be sent.
std::vector<uint8_t> RunWriteCloseRound(std::chrono::microseconds close_delay) {
  WebsocketNative ws{};
  EXPECT_EQ(WebsocketNativeConstruct(&ws, true, nullptr, nullptr), kEebusErrorOk);
  ws.is_ready = true;

  StartGate gate;
  std::atomic<bool> writers_done{false};
  std::vector<uint8_t> sent;

  std::thread drain = StartDrain(ws, gate, writers_done, sent);

  std::vector<std::thread> writers = StartWriters(ws, gate, 2);

  gate.Open();
  std::this_thread::sleep_for(close_delay);
  WebsocketNativeClose(WEBSOCKET_OBJECT(&ws), 1000, "");

  for (auto& writer : writers) {
    writer.join();
  }

  writers_done = true;
  drain.join();

  WebsocketNativeDestruct(WEBSOCKET_OBJECT(&ws));
  return sent;
}

// How many frames come after the close frame, or -1 if there is no close frame
int FramesAfterTheCloseFrame(const std::vector<uint8_t>& frames) {
  const auto close_at = std::find(frames.begin(), frames.end(), kCloseFrame);
  return (close_at == frames.end()) ? -1 : static_cast<int>(std::distance(close_at + 1, frames.end()));
}

// A data frame that comes after the close frame in the order the queue gives them out would be sent after the close
TEST(WebsocketNativeWriteRaceTest, NoDataFrameIsQueuedBehindTheCloseFrame) {
  static const int kRounds = 300;

  int rounds_with_close_frame = 0;
  for (int round = 0; round < kRounds; round++) {
    const auto frames = RunWriteCloseRound(std::chrono::microseconds(200 + (round % 7) * 100));

    const int frames_after_close = FramesAfterTheCloseFrame(frames);
    if (frames_after_close >= 0) {
      rounds_with_close_frame++;
      EXPECT_EQ(frames_after_close, 0) << "a frame follows the close frame in round " << round;
    }
  }

  // The close frame is missing only when the queue was full at that moment, which is rare with a thread that empties it
  EXPECT_GT(rounds_with_close_frame, kRounds / 2);

  EXPECT_EQ(heap_used, 0);
  CheckForMemoryLeaks();
}

}  // namespace
