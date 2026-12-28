// SPDX-License-Identifier: GPL-3.0-only
#include "certificates.h"

asm(".section .rodata\n"
    "recomp_certificates:\n"
    ".incbin \"" RECOMP_CERTIFICATES
    "\"\n"
    ".byte 0\n"
    "recomp_certificates_end:\n"
    ".previous\n");

extern "C" const unsigned char recomp_certificates[];
extern "C" const unsigned char recomp_certificates_end[];

namespace recomp::update {

const unsigned char* Certificates() {
  return recomp_certificates;
}

size_t CertificatesSize() {
  return size_t(recomp_certificates_end - recomp_certificates);
}

}  // namespace recomp::update
