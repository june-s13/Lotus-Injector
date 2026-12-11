#pragma once

// Internal header: factory functions for each concrete injector. Front-ends
// never see these — they go through lotus::makeInjector() in Injector.hpp.

#include "lotus/core/Injector.hpp"

#include <memory>

namespace lotus::methods {

std::unique_ptr<IInjector> makeCreateRemoteThread();
std::unique_ptr<IInjector> makeNtCreateThreadEx();
std::unique_ptr<IInjector> makeQueueUserApc();
std::unique_ptr<IInjector> makeSetWindowsHook();
std::unique_ptr<IInjector> makeThreadHijack();
std::unique_ptr<IInjector> makeManualMap();
std::unique_ptr<IInjector> makeReflective();

} // namespace lotus::methods
