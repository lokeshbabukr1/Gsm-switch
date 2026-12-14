# GSM Switch Rev D.6 - app <-> board protocol

The full Interface Control Document (ICD v1.0) is `GSM_Switch_RevD6_App_Device_ICD.pdf` in this folder (docs/).
Quick reference:

MQTT (TLS 8883)   gsmsw/<id>/cmd   app -> board   {"v":1,"rid":17,"pin":"1234","op":"set","ch":2,"on":true}
                  gsmsw/<id>/state board -> app   {"v":1,"rid":17,"ok":true,"online":true,"sw":[0,1,0,0],"rssi":-71,"up":5320,"fw":"D6-1.0"}
                  Last Will (retained)            {"v":1,"online":false}
                  op = set | all | get ; err = PIN | LOCK | CH | OP | VER
SMS               "1234 ON 2" "1234 OFF 2" "1234 ALL ON" "1234 ALL OFF" "1234 STATUS"
                  reply "SW1:OFF SW2:ON SW3:OFF SW4:OFF RSSI:-71" | "ERR PIN" | "ERR LOCK" | "ERR CH" | "ERR CMD"

Firmware D6-1.0 additions (see firmware/README.md):
SMS admin         "<PIN> ID 919876543210"  set device id when the SIM does not report its number (reply "ID OK <id>")
                  "<PIN> RESTORE ON|OFF"   restore outputs after power failure, or start all OFF
                  "<PIN> PIN <new>"  "<PIN> OWNER"  (ICD section 7)
Notes             SMS not starting with a 4-6 digit PIN are ignored (no reply, no lockout count).
                  The Last Will is not retained (A7670C limit); the app's first "get" detects an offline board.

