Athrill for ARM926EJ-S, with the EV3 board

Run these commands in this folder. The first one starts a small program,
which prints "Hello from ARM926 on Athrill":

  bin/athrill3-arm926 -c1 -m memory.txt -d device.txt -t 3000000 hello.elf

-t is a limit in clocks. The run ends there with exit status 1.

To start your own uImage or ELF file, use the boot tool. It needs Python 3:

  bin/athrill3-arm926-boot bin/athrill3-arm926 -m memory.txt -d device.txt -t 300000000 uImage

device.txt has the settings of the board, and ev3.dtb is the board. Athrill
looks for ev3.dtb in the folder where you run the command.

EV3RT programs, which use the TOPPERS/HRP3 kernel, run unmodified, and the
memory protection by the MMU works. EV3RT is not included. You build it
yourself.

The settings for the LCD, the buttons and the SD card are in
https://github.com/hakoniwalab/athrill-target-arm926

BUILD-INFO.txt has the commits and options of this build. The licences are in
LICENSE and LICENSE.*.

This board is compatible with LEGO(R) MINDSTORMS(R) EV3. LEGO is a trademark
of the LEGO Group, which does not sponsor this.
