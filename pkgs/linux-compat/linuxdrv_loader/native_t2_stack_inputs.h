/*- SPDX-License-Identifier: BSD-2-Clause
 * Exact external test artifacts and separately retained instruction metadata.
 * No Linux driver bytes are embedded. Generate sidecars with the retained
 * x86_profile.py output; lengths describe every executable instruction.
 */
struct t2_stack_input {
    const char *name,*sha256,*profile_sha256;
    unsigned canaries,exports;
};
static const struct t2_stack_input inputs[]={
    {"t2bce_dma","69804076ad5e80e044365bc1788b283248f4c1cd6f39ecea18f1fee8625d21ea","0f6597199a0a970f5d2ad35c9d1b85aaf84dccdefe3dd8173ef2878c8a99b7b5",12,34},
    {"t2bce_core","f367d7144c8e5c9ca97db1056d4f9c1b2c61feea2902127e0ed6b7cee264075f","f120c2a8a49fe16e04537e8efd9dda5a82ee89f72d8f24dfbab0152dfce2e9b9",10,30},
    {"t2bce_audio","dc8ff9f2983c081b91ad53a53ddd990e9b28efbff08516c69212efb076c5ca12","ba9f464aa46e9aeb6aa56b4c679a64b48db2203dee9f7c592c677c8780a5e5ca",45,0},
    {"t2bce_vhci","33e403e226c186ca2bd0762513dd4459e1fe9308959894767fcb02cbdee5203a","63aaac7f6567e2239886a4ed8961e71d25fc7b8c94b6ff1f6aa0d3508db761b9",51,0},
};
