#pragma once

// Call from an application task or ESP event handler after starting the
// default SoftAP and before stopping it. Both calls are synchronous and idempotent.
void portal_dns_start(void);
void portal_dns_stop(void);
