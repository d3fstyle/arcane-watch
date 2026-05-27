#include "EvilPortal.h"
#include "Buffer.h"
#include "settings.h"
#include "WiFiScan.h"

char apName[MAX_AP_NAME_SIZE] = "Marauder";
char index_html[MAX_HTML_SIZE] = "TEST";

WiFiScan wifi_scan_obj;
EvilPortal evil_portal_obj;
Buffer buffer_obj;
Settings settings_obj;
