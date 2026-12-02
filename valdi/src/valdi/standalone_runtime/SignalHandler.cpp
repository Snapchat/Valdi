//
//  SignalHandler.cpp
//  valdi-pc
//
//  Created by Simon Corsin on 20/12/22.
//

#ifndef __ANDROID__

#include "valdi/standalone_runtime/SignalHandler.hpp"

// backward-cpp symbolizes stack traces with backtrace_symbols() from <execinfo.h> on Linux, which
// only glibc provides. Without it (e.g. the static musl build of valdi_compiler_toolbox), crashes
// get the default signal behavior instead of a printed stack trace.
#if !defined(__linux__) || __has_include(<execinfo.h>)
#include "backward.hpp"
#define VALDI_HAS_BACKWARD_SIGNAL_HANDLING 1
#endif

namespace Valdi {

void SignalHandler::install() {
#ifdef VALDI_HAS_BACKWARD_SIGNAL_HANDLING
    static backward::SignalHandling kSignalHandle;
#endif
}

} // namespace Valdi

#endif
