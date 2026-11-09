// Copyright 2026 The Cobalt Authors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "cobalt/wasm/wasm_env.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/test/task_environment.h"
#include "base/threading/platform_thread.h"
#include "base/threading/thread.h"
#include "cobalt/wasm/test/fake_wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace cobalt {
namespace wasm {
namespace {

using test::FakeWasmEnv;

class RecordingObserver : public WasmEnv::Observer {
 public:
  void OnWasmEnvShutdown(WasmEnv& env) override {
    EXPECT_TRUE(env.has_shut_down());
    shut_down_envs.push_back(&env);
  }
  std::vector<WasmEnv*> shut_down_envs;
};

class WasmEnvTest : public testing::Test {
 protected:
  base::test::TaskEnvironment task_environment_;
};

TEST_F(WasmEnvTest, ObserversAreNotifiedOnceOnShutdown) {
  FakeWasmEnv env;
  RecordingObserver first;
  RecordingObserver second;
  env.AddObserver(&first);
  env.AddObserver(&first);  // Already observing: no-op.
  env.AddObserver(&second);
  EXPECT_TRUE(first.shut_down_envs.empty());

  env.Shutdown();
  env.Shutdown();  // Already shut down: no-op.
  EXPECT_EQ(std::vector<WasmEnv*>{&env}, first.shut_down_envs);
  EXPECT_EQ(std::vector<WasmEnv*>{&env}, second.shut_down_envs);
  EXPECT_EQ(1, env.memory_releases());
}

TEST_F(WasmEnvTest, SubclassDestructorShutsDown) {
  RecordingObserver observer;
  WasmEnv* raw_env = nullptr;
  {
    FakeWasmEnv env;
    raw_env = &env;
    env.AddObserver(&observer);
  }
  EXPECT_EQ(std::vector<WasmEnv*>{raw_env}, observer.shut_down_envs);
}

TEST_F(WasmEnvTest, ObserverAddedAfterShutdownIsNotifiedRightAway) {
  FakeWasmEnv env;
  env.Shutdown();
  RecordingObserver late;
  env.AddObserver(&late);
  EXPECT_EQ(std::vector<WasmEnv*>{&env}, late.shut_down_envs);
}

TEST_F(WasmEnvTest, PostTaskRunsOnTheInstanceThread) {
  FakeWasmEnv env;
  WasmEnv* ran_with = nullptr;
  env.PostTask(FROM_HERE,
               base::BindOnce([](WasmEnv** out, WasmEnv& env) { *out = &env; },
                              &ran_with));
  EXPECT_EQ(nullptr, ran_with);
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(&env, ran_with);
}

TEST_F(WasmEnvTest, PostTaskFromAnotherThread) {
  FakeWasmEnv env;
  const base::PlatformThreadRef instance_thread =
      base::PlatformThread::CurrentRef();
  bool ran_on_instance_thread = false;
  base::RunLoop run_loop;

  base::Thread other("other");
  ASSERT_TRUE(other.Start());
  other.task_runner()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](WasmEnv* env, base::PlatformThreadRef expected, bool* ran,
             base::OnceClosure quit) {
            env->PostTask(FROM_HERE,
                          base::BindOnce(
                              [](base::PlatformThreadRef expected, bool* ran,
                                 base::OnceClosure quit, WasmEnv&) {
                                *ran = base::PlatformThread::CurrentRef() ==
                                       expected;
                                std::move(quit).Run();
                              },
                              expected, ran, std::move(quit)));
          },
          base::Unretained(&env), instance_thread, &ran_on_instance_thread,
          run_loop.QuitClosure()));
  run_loop.Run();
  other.Stop();
  EXPECT_TRUE(ran_on_instance_thread);
}

TEST_F(WasmEnvTest, PostedTasksAreDroppedAfterShutdown) {
  FakeWasmEnv env;
  bool ran = false;
  env.PostTask(FROM_HERE,
               base::BindOnce([](bool* ran, WasmEnv&) { *ran = true; }, &ran));
  env.Shutdown();
  base::RunLoop().RunUntilIdle();
  EXPECT_FALSE(ran);
}

TEST_F(WasmEnvTest, PostedTasksAreDroppedAfterDestruction) {
  bool ran = false;
  {
    FakeWasmEnv env;
    env.PostTask(
        FROM_HERE,
        base::BindOnce([](bool* ran, WasmEnv&) { *ran = true; }, &ran));
  }
  base::RunLoop().RunUntilIdle();
  EXPECT_FALSE(ran);
}

TEST_F(WasmEnvTest, FakeMemoryIsBoundsChecked) {
  FakeWasmEnv env(16);
  env.memory()[3] = 7;
  base::span<uint8_t> bytes = env.GetMemory(3, 2);
  ASSERT_EQ(2u, bytes.size());
  EXPECT_EQ(7, bytes[0]);
  EXPECT_TRUE(env.GetMemory(16, 0).empty());
  EXPECT_TRUE(env.GetMemory(15, 2).empty());
  EXPECT_TRUE(env.GetMemory(0xffffffff, 2).empty());
  env.Shutdown();
  EXPECT_TRUE(env.GetMemory(3, 2).empty());
}

}  // namespace
}  // namespace wasm
}  // namespace cobalt
