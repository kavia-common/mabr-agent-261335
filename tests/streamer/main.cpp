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

#include "Config.h"
#include "McastStreamer.h"
#include "PacketMangler.h"
#include "ipp2/clients/IpAddress.h"
#include "ipp2/FileSystem.h"
#include "ipp2/LogOutputStderr.h"
#include "ipp2/PlaybackProperties.h"
#include "ipp2/StringUtils.h"
#include "ipp2/clients/CurlProperties.h"
#include <cstring>
#include <string>
#include <signal.h>

using namespace mcast;

namespace {
DEFINE_DEFAULT_CAT("MABR.STRMR");

constexpr char const* argsDropFront{"--drop-front"};
constexpr char const* argsDropBack{"--drop-back"};
constexpr char const* argsDropRandom{"--drop-random"};
constexpr char const* argsReorder{"--reorder"};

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
std::vector<std::string> split(std::string const& s, char delim)
{
    std::stringstream ss{s};
    std::string item;
    std::vector<std::string> ret;
    while (std::getline(ss, item, delim)) {
        ret.push_back(std::move(item));
    }
    return ret;
}

void readManglerConfig(std::string const& arg, streamer::PacketManglerConfig& manglerConfig)
{
    auto const splitted = split(arg, '=');
    if (splitted.size() != 2) {
        throw std::runtime_error("Invalid option: " + arg);
    } else if (splitted[0] == argsDropFront) {
        manglerConfig.dropFront = std::stoul(splitted[1]);
    } else if (splitted[0] == argsDropBack) {
        manglerConfig.dropBack = std::stoul(splitted[1]);
    } else if (splitted[0] == argsDropRandom) {
        manglerConfig.randomDropRate = std::stoul(splitted[1]);
    } else if (splitted[0] == argsReorder) {
        manglerConfig.reorderRate = std::stoul(splitted[1]);
    } else {
        throw std::runtime_error("Unknown option: " + splitted[0]);
    }
}

void printUsage()
{
    log_warning("Usage:");
    log_warning("  msync-streamer [options...]");
    log_warning("  --drop-front=<N>\t\tDrop <N> first segment packets");
    log_warning("  --drop-back=<N>\t\tDrop <N> last segment packets");
    log_warning("  --drop-random=<N>\t\tDrop <N>% random segment packets");
    log_warning("  --reorder=<N>\t\tReorder packets with a chance of <N>%");
}

void parseArgs(int argc, char* argv[], streamer::PacketManglerConfig& manglerConfig)
{
    for (int i = 1; i < argc; ++i) {
        readManglerConfig(argv[i], manglerConfig);
    }
}

void setLogger()
{
    auto newLogger = std::make_unique<ipp::logger::LogOutputStderr>();
    ipp::logger::setLogger(std::move(newLogger));
}

} // namespace

int main(int argc, char* argv[])
{
    setLogger();

    // first: block signals normally used to stop the process
    sigset_t mask, originalMask;

    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);

    if (sigprocmask(SIG_BLOCK, &mask, &originalMask) < 0) {
        log_error("sigprocmask");
        return 1;
    }

    // at this point we won't receive any of blocked signals
    // now: setup custom handler for process stopping signals
    memset(&act, 0, sizeof(act));
    act.sa_sigaction = sigHandler;
    act.sa_flags = SA_SIGINFO;

    sigaction(SIGTERM, &act, nullptr);
    sigaction(SIGINT, &act, nullptr);

    streamer::PacketManglerConfig manglerConfig;
    try {
        parseArgs(argc, argv, manglerConfig);
    }
    catch (std::exception const& e) {
        log_error("Invalid argument");
        log_error(e.what());
        printUsage();
        exit(1);
    }

    {
// TODO : move to config
        auto cfgStr = ipp2::fs::read(streamer::config::cfgFilePath, streamer::config::cfgFileName);
        ipp2::Properties cfg;
        ipp2::toProperties(cfgStr, {"\n", ipp2::keyValSeparator, "#"}, cfg);
        cfg.set(ipp2::PlaybackProperty::manifest_url, cfg.get<std::string>(streamer::config::key::manUrl));
        cfg.set(ipp2::PlaybackProperty::user_agent, "MSYNC_STREAMER");
        cfg.set(ipp2::PlaybackProperty::customer_id, "MSYNC_STREAMER");
        cfg.set(ipp2::PlaybackProperty::cpe_id, "MSYNC_STREAMER");
        cfg.set(ipp2::CurlProperty::max_redirects, 5);
        cfg.set(ipp2::CurlProperty::default_timeout_ms, 5000);

        streamer::McastStreamer mcastStreamer{cfg, manglerConfig};
        log_debug("McastStreamer started");

        while (active) {
            // process stop signals will be able to interrupt pselect call, since originalMask does not block them
            auto const res = pselect(0, nullptr, nullptr, nullptr, nullptr, &originalMask);
            if (res < 0 && errno != EINTR) {
                log_error("pselect");
                return 1;
            }
        }
    }
    log_debug("McastStreamer stopped");

    return 0;
}
