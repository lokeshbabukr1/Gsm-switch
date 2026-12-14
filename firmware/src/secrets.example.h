/* Copy to secrets.h (git-ignored) and fill in. GitHub Actions writes secrets.h itself
 * from the repository secrets BROKER_HOST, BOARD_USER and BOARD_PASS. */
#ifndef SECRETS_H
#define SECRETS_H

#define BROKER_HOST   "YOUR-DEPLOYMENT.ala.asia-southeast1.emqxsl.com"
#define BROKER_PORT   8883
#define BOARD_USER    "gsmsw_board"
#define BOARD_PASS    "CHANGE_ME"

#define APN           ""            /* e.g. "airtelgprs.com" or "jionet"; "" = network default */
#define DEFAULT_PIN   "1234"        /* first-boot PIN; change it by SMS: <PIN> PIN <new> */
#define DEVICE_ID     ""            /* board SIM number with country code, e.g. "919876543210";
                                       "" = read from the SIM, or set by SMS: <PIN> ID <number> */
#endif
