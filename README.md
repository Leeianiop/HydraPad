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
- Xiaos3
- OLED Display 0.42
- MAX98357AMP
- 4 Keys  

# Schematics
![TeamsCup](imagestc/11.png)   
It's just the OLED, 4 keys, and the amp wired to the Xiao 

# CAD 
Print all parts out  
To assemble, you will need M3 screws x 25mm, M3 x 10mm and M3 nuts    
## 1.  Assemble the PCB to the base   
    screw in the 4 screws as pointed to by the red arrows and lock 4 nuts in the bottom 
    ![TeamsCup](imagestc/6.png)   
## 2.  Place the Left and right clips in the sticks  
    ![TeamsCup](imagestc/3.png)   
## 3. Screw M3x25mm screws from the bottom to the top 
   ![TeamsCup](imagestc/4.png)   
## 4. Lock the nuts on the top, and after you clip it to your laptop, tighten the nuts to lock the clips up  
   ![TeamsCup](imagestc/5.png)
## 5. Now take the Lid and put the speaker wire through its hole and screw it to the Amp's terminal block
   ![TeamsCup](imagestc/1.png) 
## 6. Screw in the lid with M3 screws
   ![TeamsCup](imagestc/2.png)  
That's all; check the STEP File for the full design  

# Code  
The code is located in TeamsCupINO; it's an IDE file  
To upload it, open Arduino IDE  
Install ESP32 by Espressif Systems under Boards   
Install ESP32-audioI2S by schreibfaul1 (Audio.h) under Library  
After installation, paste the given code,   
Select XIAO_ESP32S3 as your Board and the Port you're uploading to.
Unplug the XIAO from the PCB and connect it via a USB cable to your laptop  
Hit the Upload button and plug it back into the PCB.

On your device, save your anthem as hifa.mp3 and place it on a microSD card.  
Slot it into the SD card reader  
Once the XIAO receives power (connected to the other side),  it will play hifa.mp3 out on both speakers once.  

# Make it your own  
It's now in my design, but you could add your own to the model and just keep the mechanism.   
Hope you like it :)  
