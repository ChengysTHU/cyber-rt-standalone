/*
 * Forwarding header for the idlc-generated type support.
 *
 * The generated C type support is version-specific: CycloneDDS 0.8.x
 * (Ubuntu 22.04) emits DDS_OP_TYPE_SEQ for the bounded octet sequence,
 * while 0.10.x (Ubuntu 24.04) emits DDS_OP_TYPE_BSQ and adds XTypes type
 * information.  The selected backend (third_party/cyclonedds) defines
 * CYBERRT_CYCLONEDDS_V08 for 0.8.x systems so the matching generated code
 * is compiled and included here.
 */
#if defined(CYBERRT_CYCLONEDDS_V08)
#include "underlay_message_v08.h"
#else
#include "underlay_message_v010.h"
#endif
