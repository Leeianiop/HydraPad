![HydraPad](img/10.png)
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
![TeamsCup](imagestc/9.png)   
![TeamsCup](imagestc/8.png)   
## Solder components in as shown ( Beware of the orientation )
- Xiaos3
- OLED Display 0.42
- MAX98357AMP
- 4 Keys
![TeamsCup](imagestc/11.png)  
Solder the Pin headers and place the components on it like so; you can reference the schematic 

  
Then connect the 7.4v battery to the LM2596's buck and step down to 5V,  
Solder into the big holes (Thick wires recommended). Make sure the Positive is soldered to the + sign on the board   
![TeamsCup](imagestc/12.png) 

# Schematics
It's just a wired-up SD card reader and amplifier to the Xiao on one side  
and the other trophy carries the buck and power source as well as another amplifier for its own speaker  

# CAD 
To assemble, you will need M3 screws x60mm and m3 nuts    
1.  Assemble from the inner ring first towards the outside   
    screw in the screws as pointed to by the red arrows and place nuts in the yellow-highlighted area   
    ![TeamsCup](imagestc/2.png)   
2.  Assemble the outer ring   
    ![TeamsCup](imagestc/3.png)   
3. Screw the ring down to the stand depending on if u wanna set it down  
   ![TeamsCup](imagestc/4.png)   
4. Place the PCB at the bottom and both speakers at the side
5. The battery gets placed in the right stand slot, and mount the Buck on top of the Battery as so    
   ![TeamsCup](imagestc/8.png) 
6. Screw in the speaker wire to the amplifiers as shown  
   ![TeamsCup](imagestc/11.png)  
8. Screw in the bottom lid, and you're done  
Check the STEP file for the final design    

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
