/*=============================================================================

  Library: CppMicroServices

  Copyright (c) The CppMicroServices developers. See the COPYRIGHT
  file at the top-level directory of this distribution and at
  https://github.com/CppMicroServices/CppMicroServices/COPYRIGHT .

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

  http://www.apache.org/licenses/LICENSE-2.0

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  =============================================================================*/

#ifndef CCRegisteredState_hpp
#define CCRegisteredState_hpp

#include "CCSatisfiedState.hpp"
#include "cppmicroservices/detail/CounterLatch.h"

using cppmicroservices::service::component::runtime::dto::ComponentState;

namespace cppmicroservices
{
    namespace scrimpl
    {

        /**
         * This class represents the {\code ComponentState::SATISFIED} state of a
         * component configuration. This state indicates that the component's service
         * is registered with the framework
         */
        class CCRegisteredState final : public CCSatisfiedState
        {
          public:
            CCRegisteredState();
            CCRegisteredState(std::shared_future<void> blockUntil);
            ~CCRegisteredState() override = default;
            CCRegisteredState(CCRegisteredState const&) = delete;
            CCRegisteredState& operator=(CCRegisteredState const&) = delete;
            CCRegisteredState(CCRegisteredState&&) = delete;
            CCRegisteredState& operator=(CCRegisteredState&&) = delete;

            void Register(ComponentConfigurationImpl& /*mgr*/) override {
                // no-op, already resolved
            };

            /**
             * This method is used to trigger a transition from current state to \c ACTIVE state
             */
            std::shared_ptr<ComponentInstance> Activate(ComponentConfigurationImpl& mgr,
                                                        cppmicroservices::Bundle const& clientBundle) override;
            /**
             * Refresh the registered service properties while remaining SATISFIED.
             * There is no component instance to notify until activation.
             */
            bool Modified(ComponentConfigurationImpl& mgr) override;
            /**
             * Wait until registration has finished and any in-flight Modified
             * calls have released the registration.
             */
            void
            WaitForTransitionTask() override
            {
                ready.get();
                latch.Wait();
            }

          private:
            std::shared_future<void> ready;
            detail::CounterLatch latch;
        };
    } // namespace scrimpl
} // namespace cppmicroservices
#endif // CCRegisteredState_hpp
