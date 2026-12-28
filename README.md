![TeamsCup](img/10.png)   
# HydraPad
## A Hackpad that detects if you drank water  
## Screams at you if you don't  

## How it started
I'm severely dehydrated every day :( and my water bottle is rarely refilled, so I made this project to learn PCB and CAD design as well as have a simple gadget to keep track of my hydration  

# Materials - Listed in HydraPadBOM.csv
1. 3d print filament - for printing the case 
2. M3x25 mm screw (2)  - Snapping-on laptop mechanism
3. M3 Nuts (6) - Locking in the mechanism and PCB
4. M3 x 10 mm screw (8)  - Bolting down the lid and PCB
5. Square Speakers 4 ohm (1)  - For a reminder on drinking  
6. MAX98357AMP (1)  - for amplifying audio   
7. Xiao S3 Board Sense - microcontroller and camera for detecting drinking
8. OLED display 0.42 - For displaying water stats
9. Keys (4) - For controlling the interface
10. PCB - For connecting the components
    
# PCB 
![TeamsCup](img/7.png)   
![TeamsCup](img/8.png)   
## Solder components in as shown ( Beware of the orientation )
- Xiao S3 Sense
- OLED Display 0.42
- MAX98357AMP
- 4 Keys  

# Schematics
![TeamsCup](img/11.png)   
It's just the OLED, 4 keys, and the amp wired to the Xiao 

# CAD 
Print all parts out  
To assemble, you will need M3 screws x 25mm, M3 x 10mm and M3 nuts    
## 1.  Assemble the PCB to the base   
Screw in the 4 screws as pointed to by the red arrows and lock 4 nuts in the bottom 
![TeamsCup](img/6.png)   
## 2.  Place the Left and right clips in the sticks  
![TeamsCup](img/3.png)   
## 3. Screw M3x25mm screws from the bottom to the top 
   ![TeamsCup](img/4.png)   
## 4. Lock the nuts on the top, and after you clip it to your laptop, tighten the nuts to lock the clips up  
   ![TeamsCup](img/5.png)
## 5. Now take the Lid and put the speaker wire through its hole and screw it to the Amp's terminal block
   ![TeamsCup](img/1.png) 
## 6. Screw in the lid with M3 screws
   ![TeamsCup](img/2.png)  
That's all; check the STEP File for the full design  

# Code  
   ![TeamsCup](img/9.png)  
The code has a Python file to run on your laptop and an INO to upload on your Xiao

**1. Flash the firmware**
 
PlatformIO:
1. Put `xiao_s3_hydrapad.ino` in `src/main.cpp` and use the supplied `platformio.ini`. It installs the Adafruit SSD1306 and GFX libraries.
2. Upload.
 
Arduino IDE:
1. Install the libraries **Adafruit SSD1306** and **Adafruit GFX Library**.
2. Set Board to **XIAO_ESP32S3**, **USB CDC On Boot: Enabled**, **PSRAM: OPI PSRAM**.
3. Upload.
 
**2. Install the laptop dependencies**
 
```
pip install pyserial opencv-python numpy
```
 
**3. Find the COM port**
 
Run the script with no arguments. Use the "USB Serial Device" entry.
 
```
python water_detector.py
```
 
**4. Run it**
 
```
python water_detector.py --port COM6
```
 
Close every serial monitor first, because only one program can hold the port.
 
## First run: calibration
 
Calibration starts automatically the first time.
 
1. **Step 1, act normal (about 6 s):** talk and move around, but don't drink.
2. **Step 2, drink (up to 8 s):** a 5-second countdown, then **CALIBRATING - DRINK NOW**. Take 2 to 3 sips and press **SPACE** to finish early.
3. The frames are saved to `water_frames.npz`, and a few example photos to `calibration_samples/`. Later runs skip calibration.
 
Press **c** in the window or run with `--recalibrate` to calibrate again.
 
## Using it
 
- The laptop window shows `idle` or `DRINKING`, your sip count and time since the last drink. `match` and `smooth` show how much the live view looks like your drinking frames.
- Every counted sip adds about half a droplet, and the pad beeps to confirm.
- The level drains by one droplet every 20 minutes.
- Below the minimum (3 droplets by default), the siren sounds for 90 s, pauses for 60 s and repeats, until you are back above the minimum.
 
### Keys on the HydraPad
 
| Key | Tap | Hold |
|---|---|---|
| S1 | log a sip by hand | |
| S2 | snooze the alarm for 5 minutes | |
| S3 | switch OLED page | |
| S4 | change the minimum droplets (2 to 6) | 2 s: reset today's stats |
 
### Keys in the laptop window
 
| Key | Action |
|---|---|
| c | recalibrate |
| SPACE | end the drinking capture early |
| r | reset the sip counter |
| q | quit |
 
### OLED pages
 
- **Page 1:** 8 droplets with a triangle marking the minimum, ml drunk against the 2000 ml goal, sips, time since the last sip, level, and a status line (`Hydration OK`, `Snoozed` or `DRINK WATER NOW`).
- **Page 2:** a big ml total, a goal bar, sip count, time until the next alarm, uptime and camera status.
 
## Options
 
`water_detector.py`:
 
| Option | Meaning |
|---|---|
| `--rotate 180`, `--flip` | fix an upside-down or mirrored image (use the same ones every run) |
| `--on`, `--off` | score to start and end a sip (defaults 0.6 and 0.35) |
| `--hold` | seconds the score must stay high to count a sip (default 0.5) |
| `--keep` | share of drinking frames kept at calibration (default 0.7) |
| `--remind-min` | minutes before the laptop shows a reminder banner (default 30) |
| `--no-send` | don't send sips to the HydraPad |
| `--no-samples` | don't save example photos |
 
Firmware settings are the named constants at the top of `xiao_s3_hydrapad.ino`: drain speed, ml per sip, daily goal, minimum droplets, alarm timing and alarm volume.
 
## Things to look out for
 
- **Calibrate where you'll sit.** Matching is sensitive to camera position, lighting and background. If you move the camera, recalibrate.
- **The COM port can change** after every upload or replug. Run the script with no arguments to see the current list.
- **ml numbers are estimates.** The camera can't measure volume, so each sip counts as 30 ml.
- **No `Serial.print` in the firmware.** The same USB port carries the binary camera stream.
- **Hydration level starts at 6 droplets** at power-up. Total ml and sips are saved in flash until you reset them with S4. There is no clock, so "today" means "since the last reset".
- **The alarm is very loud.** Lower `ALARM_AMPLITUDE` in the firmware if needed.
- **The amp's GAIN pin is wired to 5V**, which is its quietest setting. For a louder siren use a 100 kΩ resistor from GAIN to GND.
- **Check the schematic:** the speaker footprint is a battery holder, and the amp's Speaker+ / Speaker- pins have blank numbers.
- **The OLED shares GPIO8 and GPIO9** with the Sense board's microSD slot. Don't use the SD card with this wiring.
- **OLED address** is auto-detected between 0x3C and 0x3D.

# Stay Hydrated!
I lowk drank a lot of water to test out the detection model, so yes I'm so bloated rn 
