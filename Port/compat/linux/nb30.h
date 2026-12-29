// Linux stand-in for <nb30.h>. CLoginMode::SendPcBangLogin asks NetBIOS for the
// network adapter's MAC address. The port never reports one: Netbios always
// fails, and the client then sends its own placeholder ("111111111111").
#pragma once

#include "windows.h"

#define NCBNAMSZ 16
#define NCBRESET 0x32
#define NCBASTAT 0x33
#define NRC_GOODRET 0x00
#define NRC_SYSTEM 0x40

struct NCB {
  UCHAR ncb_command;
  UCHAR ncb_retcode;
  UCHAR ncb_lsn;
  UCHAR ncb_num;
  UCHAR* ncb_buffer;
  WORD ncb_length;
  UCHAR ncb_callname[NCBNAMSZ];
  UCHAR ncb_name[NCBNAMSZ];
  UCHAR ncb_rto;
  UCHAR ncb_sto;
  void (*ncb_post)(NCB*);
  UCHAR ncb_lana_num;
  UCHAR ncb_cmd_cplt;
};

struct ADAPTER_STATUS {
  UCHAR adapter_address[6];
  UCHAR reserved[54];
};

struct NAME_BUFFER {
  UCHAR name[NCBNAMSZ];
  UCHAR name_num;
  UCHAR name_flags;
};

inline UCHAR Netbios(NCB*) {
  return NRC_SYSTEM;
}
