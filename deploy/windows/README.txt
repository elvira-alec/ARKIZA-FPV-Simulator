FPV Simulator for Windows (64-bit)

1. Unpack the whole folder. The programs need the "data" folder next to them.
2. Start fpv_client.exe. Windows may warn about an unknown publisher, because the
   program is not signed: choose "More info", then "Run anyway".
3. Plug in your radio and open Controls. For a RadioMaster Pocket choose
   "USB Joystick" on the radio when it asks.

The flight controller here is the built-in one, which follows Betaflight closely.
Betaflight itself (SITL) runs on Linux, so you fly it when you join a Linux server.

fpv_server.exe and fpv_relay.exe are for hosting. fpv_server.exe writes server.json and
owner.token into its folder on the first start. Set "flight_controller" to "builtin".
