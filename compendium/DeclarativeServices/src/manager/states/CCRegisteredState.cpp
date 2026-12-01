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

#include "CCRegisteredState.hpp"
#include "../ComponentConfigurationImpl.hpp"
#include "CCActiveState.hpp"
#include "CCUnsatisfiedReferenceState.hpp"
#include "cppmicroservices/detail/ScopeGuard.h"

namespace cppmicroservices
{
    namespace scrimpl
    {

        CCRegisteredState::CCRegisteredState()
        {
            std::promise<void> prom;
            ready = prom.get_future();
            prom.set_value();
        }

        CCRegisteredState::CCRegisteredState(std::shared_future<void> blockUntil) : ready(std::move(blockUntil)) {}

        bool
        CCRegisteredState::Modified(ComponentConfigurationImpl& mgr)
        {
            auto logger = mgr.GetLogger();
            if (latch.CountUp())
            {
                detail::ScopeGuard sg(
                    [this, logger]()
                    {
                        try
                        {
                            latch.CountDown();
                        }
                        catch (...)
                        {
                            logger->Log(cppmicroservices::logservice::SeverityLevel::LOG_ERROR,
                                        "latch.CountDown() threw an exception during "
                                        "LatchScopeGuard cleanup in CCRegisteredState::Modified.",
                                        std::current_exception());
                        }
                    });

                std::lock_guard<std::recursive_mutex> lock(oneAtATimeMutex);
                // If activation or deactivation won the race, skip the refresh.
                // CCActiveState::Activate already updates registration properties
                // after construction; after deactivation the latch Wait in
                // WaitForTransitionTask happens before UnregisterService.
                if (mgr.GetState()->GetValue() != service::component::runtime::dto::ComponentState::SATISFIED)
                {
                    return true;
                }
                mgr.SetRegistrationProperties();
            }
            return true;
        }

        std::shared_ptr<ComponentInstance>
        CCRegisteredState::Activate(ComponentConfigurationImpl& mgr, cppmicroservices::Bundle const& clientBundle)
        {

            auto activeState = std::make_shared<CCActiveState>();
            auto currState = shared_from_this();
            bool success = false;
            while (!success && currState->GetValue() == ComponentState::SATISFIED)
            {
                success = mgr.CompareAndSetState(&currState, activeState);
            };

            if (success)
            {
                // Wait for any in-flight Modified on this state to finish so it
                // cannot SetRegistrationProperties concurrently with Activate.
                currState->WaitForTransitionTask();
                auto instance = activeState->Activate(mgr, clientBundle);
                if (!instance)
                {
                    auto state = std::dynamic_pointer_cast<ComponentConfigurationState>(activeState);
                    mgr.CompareAndSetState(&state, std::make_shared<CCRegisteredState>());
                }
                return instance;
            }
            return currState->Activate(mgr, clientBundle);
        }
    } // namespace scrimpl
} // namespace cppmicroservices
