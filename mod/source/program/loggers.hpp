#pragma once

#include <lib/log/svc_logger.hpp>
#include <program/sd_log.hpp>

/* Specify logger implementations here. */
inline exl::log::LoggerMgr<
    exl::log::SvcLogger,
    SdLogger
> Logging;
