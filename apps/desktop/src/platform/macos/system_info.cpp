/*
 * @Author: DI JUNKUN
 * @Date: 2026-09-04
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _SYSTEM_INFO_H_
#define _SYSTEM_INFO_H_

#include "platform.h"

#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <set>

#include "rd_log.h"

namespace crossdesk {

std::string GetMac() {
  struct ifaddrs* addresses = nullptr;
  if (getifaddrs(&addresses) != 0) return {};

  std::string result;
  for (struct ifaddrs* cursor = addresses; cursor; cursor = cursor->ifa_next) {
    if (!cursor->ifa_addr || cursor->ifa_addr->sa_family != AF_LINK ||
        std::strcmp(cursor->ifa_name, "en0") != 0) {
      continue;
    }
    const auto* link =
        reinterpret_cast<const struct sockaddr_dl*>(cursor->ifa_addr);
    if (link->sdl_type != IFT_ETHER) continue;
    const auto* bytes = reinterpret_cast<const unsigned char*>(
        &link->sdl_data[link->sdl_nlen]);
    char address[16] = {};
    int length = 0;
    for (int index = 0; index < link->sdl_alen; ++index) {
      length += std::snprintf(address + length, sizeof(address) - length,
                              "%.2X", bytes[index]);
    }
    result = address;
    break;
  }
  freeifaddrs(addresses);
  return result;
}

std::string GetWakeOnLanMac() {
  struct ifaddrs* addresses = nullptr;
  if (getifaddrs(&addresses) != 0) return {};

  std::set<std::string> ipv4_interfaces;
  for (struct ifaddrs* cursor = addresses; cursor; cursor = cursor->ifa_next) {
    if (cursor->ifa_name && cursor->ifa_addr &&
        cursor->ifa_addr->sa_family == AF_INET && (cursor->ifa_flags & IFF_UP) &&
        !(cursor->ifa_flags & IFF_LOOPBACK)) {
      ipv4_interfaces.insert(cursor->ifa_name);
    }
  }

  std::string best_mac;
  int best_score = -1;
  for (struct ifaddrs* cursor = addresses; cursor; cursor = cursor->ifa_next) {
    if (!cursor->ifa_name || !cursor->ifa_addr ||
        cursor->ifa_addr->sa_family != AF_LINK ||
        !(cursor->ifa_flags & IFF_UP) || (cursor->ifa_flags & IFF_LOOPBACK)) {
      continue;
    }
    const std::string name(cursor->ifa_name);
    if (name.rfind("en", 0) != 0) continue;
    const auto* link =
        reinterpret_cast<const struct sockaddr_dl*>(cursor->ifa_addr);
    if (link->sdl_type != IFT_ETHER || link->sdl_alen != 6) continue;
    const auto* bytes = reinterpret_cast<const unsigned char*>(
        &link->sdl_data[link->sdl_nlen]);
    bool all_zero = true;
    bool all_ff = true;
    for (int i = 0; i < 6; ++i) {
      if (bytes[i] != 0x00) all_zero = false;
      if (bytes[i] != 0xFF) all_ff = false;
    }
    if (all_zero || all_ff) continue;

    const int score = (ipv4_interfaces.count(name) ? 2 : 0) +
                      (name == "en0" ? 1 : 0);
    if (score > best_score) {
      char formatted[18] = {};
      std::snprintf(formatted, sizeof(formatted),
                    "%.2X:%.2X:%.2X:%.2X:%.2X:%.2X",
                    bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5]);
      best_score = score;
      best_mac = formatted;
    }
  }
  freeifaddrs(addresses);
  return best_mac;
}

std::string GetHostName() {
  char hostname[256] = {};
  if (gethostname(hostname, sizeof(hostname)) == -1) {
    LOG_ERROR("gethostname failed");
    return {};
  }
  return hostname;
}

bool IsWaylandSession() { return false; }

}  // namespace crossdesk


#endif