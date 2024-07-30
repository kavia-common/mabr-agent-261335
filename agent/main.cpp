/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2023 Liberty Global Service B.V.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "MabrMgr.h"
#include "ipp2/LogOutputRdk.h"
#include "ipp2/LogOutputStderr.h"
#include <cstring>
#include <signal.h>

namespace {

auto active = true;

struct sigaction act;
bool isStopSignal(int signum)
{
    auto ret = false;
    switch (signum) {
        case SIGINT:
        case SIGTERM:
            ret = true;
            break;
        default:
            break;
    }
    return ret;
}

void sigHandler(int signum, siginfo_t* info, void* /*ctx*/)
{
    fprintf(stderr, "received signal %d from process %lu\n", signum, (unsigned long)info->si_pid);

    if (isStopSignal(signum)) {
        if (!active) {
            abort();
        }
        active = false;
    }
}

void setLogger()
{
    std::unique_ptr<ipp::logger::LogOutput> newLogger;

#if defined(BUILD_PC) || defined(BUILD_RDK_REFERENCE)
    newLogger = std::make_unique<ipp::logger::LogOutputStderr>();
#else
    std::string const initFile = "/etc/debug.ini";
    newLogger = std::make_unique<ipp::logger::LogOutputRdk>(initFile);
#endif

    ipp::logger::setLogger(std::move(newLogger));
}

} // namespace


int main(int /*argc*/, char** /*argv*/)
{
    setLogger();

    // first: block signals normally used to stop the process
    sigset_t mask, originalMask;

    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);

    if (sigprocmask(SIG_BLOCK, &mask, &originalMask) < 0) {
        perror("sigprocmask");
        return 1;
    }

    // at this point we won't receive any of blocked signals
    // now: setup custom handler for process stopping signals
    memset(&act, 0, sizeof(act));
    act.sa_sigaction = sigHandler;
    act.sa_flags = SA_SIGINFO;

    sigaction(SIGTERM, &act, nullptr);
    sigaction(SIGINT, &act, nullptr);

    fprintf(stderr, "mABR starting\n");
    {
        mcast::MabrMgr mabrMgr;

        while (active) {
            // process stop signals will be able to interrupt pselect call, since originalMask does not block them
            auto const res = pselect(0, nullptr, nullptr, nullptr, nullptr, &originalMask);
            if (res < 0 && errno != EINTR) {
                perror("pselect");
                return 1;
            }
        }
    }
    fprintf(stderr, "mABR stopped\n");
    return 0;
}
