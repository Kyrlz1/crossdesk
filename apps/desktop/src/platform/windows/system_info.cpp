#include "platform.h"

#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <cstdio>
#include <vector>

#include "rd_log.h"

namespace crossdesk {
namespace {

bool IsValidMacBytes(const BYTE* bytes, ULONG length) {
  if (!bytes || length != 6) return false;
  bool all_zero = true;
  bool all_ff = true;
  for (ULONG i = 0; i < 6; ++i) {
    if (bytes[i] != 0x00) all_zero = false;
    if (bytes[i] != 0xFF) all_ff = false;
  }
  return !all_zero && !all_ff;
}

std::string FormatMacBytes(const BYTE* bytes) {
  char address[18] = {};
  sprintf_s(address, sizeof(address), "%.2X:%.2X:%.2X:%.2X:%.2X:%.2X",
            bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5]);
  return address;
}

}  // namespace

std::string GetMac() {
  IP_ADAPTER_INFO adapters[16] = {};
  DWORD size = sizeof(adapters);
  if (GetAdaptersInfo(adapters, &size) != ERROR_SUCCESS) return {};

  char address[16] = {};
  int length = 0;
  const PIP_ADAPTER_INFO adapter = adapters;
  for (UINT index = 0; index < adapter->AddressLength; ++index) {
    length += sprintf_s(address + length, sizeof(address) - length, "%.2X",
                        adapter->Address[index]);
  }
  return address;
}

std::string GetWakeOnLanMac() {
  ULONG bytes = 16384;
  std::vector<unsigned char> buffer(bytes);
  auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
  constexpr ULONG kFlags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                           GAA_FLAG_SKIP_DNS_SERVER;
  ULONG code = GetAdaptersAddresses(AF_UNSPEC, kFlags, nullptr, adapters, &bytes);
  if (code == ERROR_BUFFER_OVERFLOW) {
    buffer.resize(bytes);
    adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    code = GetAdaptersAddresses(AF_UNSPEC, kFlags, nullptr, adapters, &bytes);
  }
  if (code != NO_ERROR) return {};

  std::string best_mac;
  int best_score = -1;
  for (auto* a = adapters; a; a = a->Next) {
    if (a->OperStatus != IfOperStatusUp ||
        (a->IfType != IF_TYPE_ETHERNET_CSMACD &&
         a->IfType != IF_TYPE_IEEE80211) ||
        !IsValidMacBytes(a->PhysicalAddress, a->PhysicalAddressLength)) {
      continue;
    }
    MIB_IF_ROW2 row{};
    row.InterfaceLuid = a->Luid;
    if (GetIfEntry2(&row) != NO_ERROR ||
        !row.InterfaceAndOperStatusFlags.HardwareInterface) {
      continue;
    }
    // Prefer wired Ethernet over Wi-Fi, and adapters with an assigned IP.
    int score = (a->IfType == IF_TYPE_ETHERNET_CSMACD ? 2 : 0) +
                (a->FirstUnicastAddress != nullptr ? 1 : 0);
    if (score > best_score) {
      best_score = score;
      best_mac = FormatMacBytes(a->PhysicalAddress);
    }
  }
  return best_mac;
}

std::string GetHostName() {
  // Read Unicode directly; Winsock's narrow hostname is not guaranteed UTF-8.
  DWORD size = 0;
  if (!GetComputerNameExW(ComputerNameDnsHostname, nullptr, &size) &&
      GetLastError() != ERROR_MORE_DATA) {
    LOG_ERROR("GetComputerNameExW size query failed: {}", GetLastError());
    return {};
  }
  if (size == 0) return {};

  std::wstring hostname(size, L'\0');
  if (!GetComputerNameExW(ComputerNameDnsHostname, hostname.data(), &size)) {
    LOG_ERROR("GetComputerNameExW failed: {}", GetLastError());
    return {};
  }
  if (size == 0) return {};

  const int length = static_cast<int>(size);
  const int utf8_size =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, hostname.data(),
                          length, nullptr, 0, nullptr, nullptr);
  if (utf8_size == 0) {
    LOG_ERROR("Hostname UTF-8 size query failed: {}", GetLastError());
    return {};
  }
  std::string utf8_name(utf8_size, '\0');
  if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, hostname.data(),
                          length, utf8_name.data(), utf8_size, nullptr,
                          nullptr) == 0) {
    LOG_ERROR("Hostname UTF-8 conversion failed: {}", GetLastError());
    return {};
  }
  return utf8_name;
}

bool IsWaylandSession() { return false; }

}  // namespace crossdesk
