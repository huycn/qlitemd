#include "md_js_runtime.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include <gtest/gtest.h>

// Error handling: exception messages are consumed, corrupt bytecode fails the
// engine without crashing, and a cancelled runtime can be loaded again.

namespace {

class ScopedJsContext {
 public:
  ScopedJsContext() : runtime_(JS_NewRuntime()) {
    if (runtime_ != nullptr) {
      context_ = JS_NewContext(runtime_);
    }
  }
  ~ScopedJsContext() {
    if (context_ != nullptr) {
      JS_FreeContext(context_);
    }
    if (runtime_ != nullptr) {
      JS_FreeRuntime(runtime_);
    }
  }
  ScopedJsContext(const ScopedJsContext&) = delete;
  ScopedJsContext& operator=(const ScopedJsContext&) = delete;
  JSContext* context() const { return context_; }

 private:
  JSRuntime* runtime_ = nullptr;
  JSContext* context_ = nullptr;
};

}  // namespace

TEST(MdJsRuntimeTest, TakesPendingExceptionMessage) {
  ScopedJsContext js;
  ASSERT_NE(js.context(), nullptr);
  JS_ThrowTypeError(js.context(), "boom");
  const std::string message = MdJsRuntime::TakeExceptionMessage(js.context());
  EXPECT_NE(message.find("boom"), std::string::npos) << message;
}

TEST(MdJsRuntimeTest, CheckResultAcceptsNonException) {
  ScopedJsContext js;
  ASSERT_NE(js.context(), nullptr);
  const JSValue value = JS_NewInt32(js.context(), 1);
  std::string error;
  EXPECT_TRUE(MdJsRuntime::CheckResult(js.context(), value, "probe", &error));
  EXPECT_TRUE(error.empty()) << error;
  JS_FreeValue(js.context(), value);
}

TEST(MdJsRuntimeTest, CorruptBytecodeFailsLoad) {
  const uint8_t garbage[] = {0xde, 0xad, 0xbe, 0xef};
  MdJsRuntime runtime;
  EXPECT_FALSE(runtime.EnsureLoaded(
      {MdJsPayload{garbage, static_cast<uint32_t>(sizeof(garbage)), "garbage"}},
      {}, {}));
  EXPECT_TRUE(runtime.status().permanently_failed);
}

TEST(MdJsRuntimeTest, InterruptStopsEvalAndResetAllowsReload) {
  MdJsRuntime runtime;
  ASSERT_TRUE(runtime.EnsureLoaded({}, {}, {}));
  std::atomic<bool> cancel{false};
  runtime.SetInterruptFlag(&cancel);

  std::thread canceller([&cancel] {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    cancel.store(true, std::memory_order_relaxed);
  });
  const auto start = std::chrono::steady_clock::now();
  const bool eval_ok = runtime.Eval("while (true) {}", "spin");
  const auto elapsed = std::chrono::steady_clock::now() - start;
  canceller.join();

  EXPECT_FALSE(eval_ok);
  EXPECT_LT(elapsed, std::chrono::seconds(2));
  EXPECT_TRUE(runtime.status().loaded);

  runtime.ResetForReload();
  EXPECT_FALSE(runtime.status().loaded);
  EXPECT_FALSE(runtime.status().permanently_failed);

  cancel.store(false, std::memory_order_relaxed);
  EXPECT_TRUE(runtime.EnsureLoaded({}, {}, {}));
  EXPECT_TRUE(runtime.Eval("1 + 1", "ok"));
}

// Engines hold JS references; on_fail is where they release them.
TEST(MdJsRuntimeTest, ResetForReloadInvokesOnFail) {
  MdJsRuntime runtime;
  int calls = 0;
  runtime.set_on_fail([&calls](JSContext*) { ++calls; });
  ASSERT_TRUE(runtime.EnsureLoaded({}, {}, {}));
  runtime.ResetForReload();
  EXPECT_EQ(calls, 1);
}
