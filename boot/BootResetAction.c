/*
 * Sequences the necessary post-reset actions from as soon as we are able to run C
 */

/***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************

 */

#include "boot.h"
#include "BootEEPROM.h"
#include "BootFlash.h"
#include "BootFATX.h"
#include "xbox.h"
#include "cpu.h"
#include "config.h"
/*
#include "audio.h"
*/
#include "video.h"
#include "memory_layout.h"
#include "encoder.h"

DWORD *dwaTitleArea;

JPEG jpegBackdrop;

CONFIGENTRY kernel_config;

int nTempCursorMbrX, nTempCursorMbrY;

extern volatile int nInteruptable;

volatile CURRENT_VIDEO_MODE_DETAILS currentvideomodedetails;
/*
volatile AC97_DEVICE ac97device;

volatile AUDIO_ELEMENT_SINE aesTux;
volatile AUDIO_ELEMENT_SINE aesSong;
volatile AUDIO_ELEMENT_NOISE aenTux;
*/
extern KNOWN_FLASH_TYPE aknownflashtypesDefault[];


void FlashBIOS(void);

/*
const SONG_NOTE songnoteaIntro[] = {
	{  370, 200, 207 },
	{  730, 200, 207 },
	{ 1080, 200, 207 },
	{ 1460, 200, 184 },
	{ 1630, 200, 207 },
	{ 2000, 200, 207 },
	{ 2150, 200, 207 },
	{ 2520, 200, 207 },
	{ 2680, 200, 184 },
	{ 2830, 200, 207 },
	{ 3190, 200, 207 },
	{ 3550, 200, 184 },
	{ 3720, 200, 207 },
	{ 3900, 200, 207 },
	{ 4250, 200, 207 },
	{ 4400, 200, 207 },
	{ 4760, 200, 184 },
	{ 4900, 200, 207 },
	{ 5260, 200, 207 },
	{ 6000, 0, 0 }
};
*/

int usedVideoMode = -1;

void DisplayXboxVersion(void)
{
	char Ver[20] = {0};
	char xboxVersion[20] = {0};
	DWORD value;
	
	printk("Video Encoder Detected: ");
	if ( video_encoder == ENCODER_CONEXANT )
		printk("Conexant");
	else if ( video_encoder == ENCODER_FOCUS )
		printk("Focus");
	else
		printk("Xcalibur");
			
	// detect xbox version
	Ver[0] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[1] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[2] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[3] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[4] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[5] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[6] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[7] = I2CTransmitByteGetReturn(0x10, 2);
	Ver[8] = I2CTransmitByteGetReturn(0x10, 2);
	
	Ver[3] = 0;
	
//	printk("keks: ");
//	printk(Ver);
	
	strcpy(xboxVersion, "XBOX UNKNOWN");
	if (strcmp((char*)Ver,"P2L")==0) strcpy(xboxVersion,"XBOX V1.6");
	
//	printk("  Xbox Version: ");
//	printk(xboxVersion);
	printk("\n");
	
}

#ifdef FLASH
// Xecuter 3: name the bank a 4-bit select picks (R3DUX CPLD decode, BANK_SELECT = NOT nibble)
static void X3PrintBank(BYTE bNibble) {
	BYTE s=(~bNibble)&0x0f;
	if(s>=8) printk("256K bank %d", 0x10-s);
	else if(s>=4) printk("512K bank %d%d", (7-s)*2+1, (7-s)*2+2);
	else if(s==3 || s==0) printk("1MB bank 1234");
	else if(s==2) printk("1MB bank 5678");
	else printk("2MB");
}

// Xecuter 3: raw switch reading (F501) and software bank (F502)
static void X3PrintStatus(void) {
	BYTE bCtl, bSts;
	if(IoInputByte(0xf500)!=0xe1) return;
	bCtl=IoInputByte(0xf501);
	bSts=IoInputByte(0xf502);
	VIDEO_ATTR=0xffc8c8c8;
	printk("X3: ");
	VIDEO_ATTR=0xffc8c800;
	printk("F501=%02x F502=%02x  ", bCtl, bSts);
	if(bSts&0x80) {
		printk("soft bank: ");
		X3PrintBank(bSts&0x0f);
	} else {
		printk("switches %x: ", bCtl&0x0f);
		X3PrintBank(bCtl&0x0f);
	}
	printk("\n");
}
#endif

#ifdef HDTV_TUNER
// Test build only: live tuning of the Conexant (1.0-1.3) registers in 480p,
// to find why blue shows as green through an HDMI adapter.
// D-pad up/down = register, left/right = bit, A = toggle bit, Y = undo all, B = done.
static void HdtvFillRect(int x, int y, int w, int h, DWORD c) {
	int i, j;
	DWORD *fb=(DWORD *)FRAMEBUFFER_START;
	for(j=y;j<y+h;j++) for(i=x;i<x+w;i++) fb[j*currentvideomodedetails.m_dwWidthInPixels+i]=c;
}

static void HdtvTuner(void) {
	static const BYTE regs[]={0x2e, 0x32, 0xc6, 0xce, 0x3c, 0x3e, 0x40};
	#define HDTV_TUNER_N (sizeof(regs)/sizeof(regs[0]))
	BYTE orig[HDTV_TUNER_N], val[HDTV_TUNER_N];
	int r=0, bit=7, i, change=1, y0, x0;
	if(video_encoder!=ENCODER_CONEXANT || currentvideomodedetails.m_dwWidthInPixels!=720) return;
	for(i=0;i<HDTV_TUNER_N;i++) orig[i]=val[i]=(BYTE)I2CTransmitByteGetReturn(0x45, regs[i]);
	// colour bars: red, green, blue, white, grey
	y0=currentvideomodedetails.m_dwMarginYInLinesRecommended+330;
	x0=currentvideomodedetails.m_dwMarginXInPixelsRecommended;
	HdtvFillRect(x0,      y0, 100, 60, 0xffff0000);
	HdtvFillRect(x0+110,  y0, 100, 60, 0xff00ff00);
	HdtvFillRect(x0+220,  y0, 100, 60, 0xff0000ff);
	HdtvFillRect(x0+330,  y0, 100, 60, 0xffffffff);
	HdtvFillRect(x0+440,  y0, 100, 60, 0xff808080);
	VIDEO_ATTR=0xffffff00;
	printk("HDTV TUNER  bars: red green blue white grey\n");
	printk("Up/Down reg  Left/Right bit  A toggle  Y undo all  B done\n");
	{
		int ty=VIDEO_CURSOR_POSY;
		while(1) {
			USBGetEvents();
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_UP)==1 && r>0) { r--; change=1; }
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_DOWN)==1 && r<HDTV_TUNER_N-1) { r++; change=1; }
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_LEFT)==1 && bit<7) { bit++; change=1; }
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_PAD_RIGHT)==1 && bit>0) { bit--; change=1; }
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_KEY_A)==1) {
				val[r]^=(1<<bit);
				I2CWriteBytetoRegister(0x45, regs[r], val[r]);
				change=1;
			}
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_KEY_D)==1) { // Y
				for(i=0;i<HDTV_TUNER_N;i++) { val[i]=orig[i]; I2CWriteBytetoRegister(0x45, regs[i], val[i]); }
				change=1;
			}
			if(risefall_xpad_BUTTON(TRIGGER_XPAD_KEY_B)==1) break;
			if(change) {
				BootVideoClearScreen(&jpegBackdrop, ty, ty+48);
				VIDEO_CURSOR_POSY=ty;
				VIDEO_CURSOR_POSX=x0*4;
				for(i=0;i<HDTV_TUNER_N;i++) {
					VIDEO_ATTR=(i==r)?0xffffffff:0xff909090;
					printk("%02x=%02x%s ", regs[i], val[i], (val[i]!=orig[i])?"*":"");
				}
				printk("\n");
				VIDEO_CURSOR_POSX=x0*4;
				VIDEO_ATTR=0xffffffff;
				printk("reg %02x bit %d (now %d)\n", regs[r], bit, (val[r]>>bit)&1);
				change=0;
			}
		}
		VIDEO_ATTR=0xffffffff;
		VIDEO_CURSOR_POSY=ty+48;
		VIDEO_CURSOR_POSX=x0*4;
	}
}
#endif

static int startCursorY = 0;
void ClearScreen (void) {
		BootVideoClearScreen(&jpegBackdrop, startCursorY, VIDEO_CURSOR_POSY+1);
		VIDEO_CURSOR_POSY = startCursorY;
}
//////////////////////////////////////////////////////////////////////
//
//  BootResetAction()

extern void BootResetAction ( void ) {
//	__int64 i64Timestamp;
	bool fMbrPresent=false;
	bool fSeenActive=false;
	int nActivePartitionIndex=0;
	int nFATXPresent=false;
	int nTempCursorX, nTempCursorY;
        int temp;

 		
        memcpy(&cromwell_config,(void*)(0x03A00000+0x20),4);
        memcpy(&cromwell_retryload,(void*)(0x03A00000+0x24),4);
	memcpy(&cromwell_loadbank,(void*)(0x03A00000+0x28),4);
        memcpy(&cromwell_Biostype,(void*)(0x03A00000+0x2C),4);
 	
 	cromwell_haverombios = 1;

	VIDEO_CURSOR_POSX=40;
	VIDEO_CURSOR_POSY=140; 	
        
	VIDEO_AV_MODE = 0xff;
	nInteruptable = 0;	
/*
		
#if INCLUDE_FILTROR
	// clear down channel quality stats
	bfcqs.m_dwBlocksFromPc=0;
	bfcqs.m_dwCountChecksumErrorsSeenFromPc=0;
	bfcqs.m_dwBlocksToPc=0;
	bfcqs.m_dwCountTimeoutErrorsSeenToPc=0;
#endif
        
  */      
         
	// prep our BIOS console print state

	VIDEO_ATTR=0xffffffff;

#if INCLUDE_FILTROR
	BootFiltrorSendArrayToPc("\nBOOT: starting BootResetAction()\n\r", 34);
#endif

	// init malloc() and free() structures
      
        
	MemoryManagementInitialization((void *)MEMORYMANAGERSTART, MEMORYMANAGERSIZE);
	


	BootInterruptsWriteIdt();	
	//bprintf("BOOT: done interrupts\n\r");


	// initialize the PCI devices
	//bprintf("BOOT: starting PCI init\n\r");
	BootPciPeripheralInitialization();
	// Reset the AGP bus and start with good condition
	BootAGPBUSInitialization();
	
	//bprintf("BOOT: done with PCI initialization\n\r");

	// We disable The CPU Cache
       	cache_disable();
	// We Update the Microcode of the CPU
	display_cpuid_update_microcode();
       	// We Enable The CPU Cache
       	cache_enable();
       	//setup_ioapic();
	// We look how much memory we have ..
	BootDetectMemorySize();     
	
	BootEepromReadEntireEEPROM();
	bprintf("BOOT: Read EEPROM\n\r");
//	DumpAddressAndData(0, (BYTE *)&eeprom, 256);
        
        // Load and Init the Background image
        
	dwaTitleArea = malloc(1024*64);
        // clear the Video Ram
	memset((void *)FRAMEBUFFER_START,0x00,0x400000);
	
	BootVgaInitializationKernelNG((CURRENT_VIDEO_MODE_DETAILS *)&currentvideomodedetails);

	//bprintf("BOOT: kern VGA init done\n\r");
        
	{ // decode and malloc backdrop bitmap
		extern int _start_backdrop, _end_backdrop;
		BootVideoJpegUnpackAsRgb(
			(BYTE *)&_start_backdrop,
			((DWORD)(&_end_backdrop)-(DWORD)(&_start_backdrop)),
			&jpegBackdrop
		);
	}
	//bprintf("BOOT: backdrop unpacked\n\r");
        
	// display solid red frontpanel LED while we start up
	I2cSetFrontpanelLed(I2C_LED_RED0 | I2C_LED_RED1 | I2C_LED_RED2 | I2C_LED_RED3 );
       
   
       
	// paint the backdrop
#ifndef DEBUG_MODE
	BootVideoClearScreen(&jpegBackdrop, 0, 0xffff);
#endif
	//bprintf("BOOT: done backdrop\n\r");

	nInteruptable = 1;	      
       
	I2CTransmitWord(0x10, 0x1a01); // unknown, done immediately after reading out eeprom data
	I2CTransmitWord(0x10, 0x1b04); // unknown

	// Audio Section
	/*
	BootAudioInit(&ac97device);
	ConstructAUDIO_ELEMENT_SINE(&aesTux, 1000);  // constructed silent, manipulated in video IRQ that moves tux
	BootAudioAttachAudioElement(&ac97device, (AUDIO_ELEMENT *)&aesTux);
	ConstructAUDIO_ELEMENT_SINE(&aesSong, 1000);  // constructed silent, manipulated in video IRQ that moves tux
	aesSong.m_paudioelement.m_pvPayload=(SONG_NOTE *)&songnoteaIntro[0];
	aesSong.m_saVolumePerHarmonicZeroIsNone7FFFIsFull[0]=0x1fff;
	aesSong.m_paudioelement.m_bStageZeroIsAttack=3; // silenced initially until first note
	aesSong.m_paudioelement.m_bStageZeroIsAttack=3; // silenced initially until first note
	BootAudioAttachAudioElement(&ac97device, (AUDIO_ELEMENT *)&aesSong);
	ConstructAUDIO_ELEMENT_NOISE(&aenTux);  // constructed silent, manipulated in video IRQ that moves tux
	BootAudioAttachAudioElement(&ac97device, (AUDIO_ELEMENT *)&aenTux);
	BootAudioPlayDescriptors(&ac97device);
	*/

	/* Here, the interrupts are Switched on now */
	BootPciInterruptEnable();
        /* We allow interrupts */
	nInteruptable = 1;	
	

	I2CTransmitWord(0x10, 0x1901); // no reset on eject
        //I2CTransmitWord(0x10, 0x0c01); // close DVD tray
     //   I2CTransmitWord(0x10, 0x0c00); // eject DVD tray
       // while(1);
         
	VIDEO_CURSOR_POSY=currentvideomodedetails.m_dwMarginYInLinesRecommended;
	VIDEO_CURSOR_POSX=(currentvideomodedetails.m_dwMarginXInPixelsRecommended/*+64*/)*4;

#if 0
	if (cromwell_config==XROMWELL) 	printk("\2Xbox Linux XROMWELL  " VERSION "\2\n" );
	if (cromwell_config==CROMWELL)	printk("\2Xbox Linux Cromwell BIOS  " VERSION "\2\n" );
	VIDEO_CURSOR_POSY=currentvideomodedetails.m_dwMarginYInLinesRecommended+32;
	VIDEO_CURSOR_POSX=(currentvideomodedetails.m_dwMarginXInPixelsRecommended/*+64*/)*4;
	printk( __DATE__ " -  http://xbox-linux.org\n");
	VIDEO_CURSOR_POSX=(currentvideomodedetails.m_dwMarginXInPixelsRecommended/*+64*/)*4;
	printk("(C)2002-2004 Xbox Linux Team   RAM : %d MB  ",xbox_ram);
	if (cromwell_config==CROMWELL) {
		printk("(Load Tries: %d Bank: %d ",cromwell_retryload,cromwell_loadbank);
		if (cromwell_Biostype == 0) printk("Bios: 256k)");
		if (cromwell_Biostype == 1) printk("Bios: 1MB)");
	}
        printk("\n");
#endif

	printk("\2"PROG_NAME" "VERSION"\n\n");
	printk("Based on Cromwell (C)2002-2004 Xbox Linux Team - Licensed under the GPL\n");
        printk("Danger!  Flashing option may destroy your XBOX.\n");
        printk("Now with support for *many* more FlashROMs!\n");
	printk("See xbox-scene.info or xbox-scene discord server for help!\n");
        printk("\n");
    
#ifdef HDTV_TUNER
	HdtvTuner();
#endif
	// capture title area
	BootVideoBlit(&dwaTitleArea[0], currentvideomodedetails.m_dwWidthInPixels*4, ((DWORD *)FRAMEBUFFER_START)+(currentvideomodedetails.m_dwMarginYInLinesRecommended*currentvideomodedetails.m_dwWidthInPixels), currentvideomodedetails.m_dwWidthInPixels*4, 64);

	nTempCursorX=VIDEO_CURSOR_POSX;
	nTempCursorY=VIDEO_CURSOR_POSY;
	startCursorY=VIDEO_CURSOR_POSY;

#if 0
	VIDEO_ATTR=0xffc8c8c8;
	printk("Xbox Rev: ");
	VIDEO_ATTR=0xffc8c800;
	if((PciReadDword(BUS_0, DEV_1, 0, 0x08)&0xff)<=0xb2) {
		printk("v1.0  ");
	} else {
		printk("v1.1  ");
	}

	
        
	{
		int n, nx;
		I2CGetTemperature(&n, &nx);
		VIDEO_ATTR=0xffc8c8c8;
		printk("CPU Temp: ");
		VIDEO_ATTR=0xffc8c800;
		printk("%doC  ", n);
		VIDEO_ATTR=0xffc8c8c8;
		printk("M/b Temp: ");
		VIDEO_ATTR=0xffc8c800;
		printk("%doC  \n", nx);
	}
#endif

#ifdef REPORT_VIDEO_MODE

	VIDEO_ATTR=0xffc8c8c8;
	printk("AV: ");
	VIDEO_ATTR=0xffc8c800;

	switch(currentvideomodedetails.m_bAvPack) {
		case 0:
			printk("Scart");
			break;
		case 1:
			printk("HDTV");
			break;
		case 2:
			printk("VGA");
			break;
		case 3:
			printk("Type 3");
			break;
		case 4:
			printk("SVideo");
			break;
		case 5:
			printk("Type 5");
			break;
		case 6:
			printk("Composite");
			break;
	}

	printk("\n");
#endif



		I2cSetFrontpanelLed(I2C_LED_RED0 | I2C_LED_RED1 | I2C_LED_RED2 | I2C_LED_RED3 );

		VIDEO_ATTR=0xffffffff;

		// gggb while waiting for Ethernet & Hdd

		I2cSetFrontpanelLed(I2C_LED_GREEN0 | I2C_LED_GREEN1 | I2C_LED_GREEN2);


#ifdef DO_ETHERNET
				// init Ethernet
		printk("Initializing Ethernet... ");
		{
			int n=BootStartUpEthernet();
			if(n) { printk("Error %d\n", n); } else { printk("OK\n"); }
		}
#endif

		// set Ethernet MAC address from EEPROM
	        
	        {
		volatile BYTE * pb=(BYTE *)0xfef000a8;  // Ethernet MMIO base + MAC register offset (<--thanks to Anders Gustafsson)
		int n;
		for(n=5;n>=0;n--) { *pb++=	eeprom.MACAddress[n]; } // send it in backwards, its reversed by the driver
	        }

//		BootEepromPrintInfo();


		printk("BOOT: start USB init\n");
		BootStartUSB();

			// init the HDD and DVD
		VIDEO_ATTR=0xffc8c8c8;
		printk("Initializing IDE Controller\n");

			// wait around for HDD to become ready
		

		BootIdeWaitNotBusy(0x1f0);
                wait_ms(200);
		
		printk("Ready\n");

					// reuse BIOS status area

#ifndef DEBUG_MODE
		BootVideoClearScreen(&jpegBackdrop, nTempCursorY, VIDEO_CURSOR_POSY+1);  // blank out volatile data area
#endif
		VIDEO_CURSOR_POSX=nTempCursorX;
		VIDEO_CURSOR_POSY=nTempCursorY;

		// system info section: printed after the volatile area is cleared so it stays on screen
		VIDEO_ATTR=0xffc8c8c8;
		DisplayXboxVersion();

#ifdef FLASH
		{
		OBJECT_FLASH of;
		memset(&of,0x00,sizeof(of));
		of.m_pbMemoryMappedStartAddress=(BYTE *)LPCFlashadress;
		BootFlashGetDescriptor(&of, (KNOWN_FLASH_TYPE *)&aknownflashtypesDefault[0]);
		VIDEO_ATTR=0xffc8c8c8;
		printk("Flash: ");
		VIDEO_ATTR=0xffc8c800;
		printk("%s (%02x %02x)\n", of.m_szFlashDescription, of.m_bManufacturerId, of.m_bDeviceId);
		}
		X3PrintStatus();
#endif

		VIDEO_ATTR=0xffc8c8c8;
		bprintf("Entering BootIdeInit()\n");
		BootIdeInit();	// prints the HDD: and DVD: lines
		printk("\n");

		nTempCursorMbrX=VIDEO_CURSOR_POSX;
		nTempCursorMbrY=VIDEO_CURSOR_POSY;

			// HDD Partition Table dump

		{
			BYTE ba[512];
			memset(ba,0x00,sizeof(ba));
			if(BootIdeReadSector(0, &ba[0], 0, 0, 512)) {
				printk("Unable to read HDD first sector getting partition table\n");
			} else {

				if( (ba[0x1fe]==0x55) && (ba[0x1ff]==0xaa) ) fMbrPresent=true;

				if(fMbrPresent) {
					volatile BYTE * pb;
					int n=0, nPos=0;
#ifdef DISPLAY_MBR_INFO
					char sz[512];
					memset(sz,0x00,sizeof(sz));

					VIDEO_ATTR=0xffe8e8e8;
					printk("MBR Partition Table:\n");
#endif
					pb=&ba[0x1be];
					n=0; nPos=0;
					while(n<4) {
#ifdef DISPLAY_MBR_INFO
						nPos=sprintf(sz, " hda%d: ", n+1);
#endif
						if(pb[0]&0x80) {
							nActivePartitionIndex=n;
							fSeenActive=true;
#ifdef DISPLAY_MBR_INFO
							nPos+=sprintf(&sz[nPos], "boot\t");
#endif
						} else {
#ifdef DISPLAY_MBR_INFO
							nPos+=sprintf(&sz[nPos], "   \t");
#endif
						}

#ifdef DISPLAY_MBR_INFO
	//					nPos+=sprintf(&sz[nPos],"type:%02X\tStart: %02X/%02X/%02X\tEnd: %02X/%02X/%02X  ", pb[4], pb[1],pb[2],pb[3],pb[5],pb[6],pb[7]);
						switch(pb[4]) {
							case 0x00:
								nPos+=sprintf(&sz[nPos],"Empty\t");
								break;
							case 0x82:
								nPos+=sprintf(&sz[nPos],"Swap\t");
								break;
							case 0x83:
								nPos+=sprintf(&sz[nPos],"Ext2 \t");
								break;
							case 0x1e:
								nPos+=sprintf(&sz[nPos],"FATX\t");
								break;
							default:
								nPos+=sprintf(&sz[nPos],"0x%02X\t", pb[4]);
								break;
						}
						if(pb[4]) {
							VIDEO_ATTR=0xffc8c8c8;
							if(pb[0]&0x80) VIDEO_ATTR=0xffd8d8d8;
							nPos+=sprintf(&sz[nPos],"Start: 0x%08x \tTotal: 0x%08x\t(%dMB)\n", *((DWORD *)&pb[8]), *((DWORD *)&pb[0xc]), (*((DWORD*)&pb[0xc]))/2048 );
						} else {
							VIDEO_ATTR=0xffa8a8a8;
							sz[nPos++]='\n'; sz[nPos]='\0';
						}
						printk(sz);
#endif
						n++; pb+=16;
					}

					printk("\n");

					VIDEO_ATTR=0xffffffff;
				} else { // no mbr signature
					;
				}
				BootIdeReadSector(0, &ba[0], 3, 0, 512);
				if(ba[0] == 'B' && ba[1] == 'R' && ba[2] == 'F' && ba[3] == 'R') nFATXPresent = true;
			}
		}

			// if we made it this far, lets have a solid green LED to celebrate
		I2cSetFrontpanelLed(
			I2C_LED_GREEN0 | I2C_LED_GREEN1 | I2C_LED_GREEN2 | I2C_LED_GREEN3
		);

//	printk("i2C=%d SMC=%d, IDE=%d, tick=%d una=%d unb=%d\n", nCountI2cinterrupts, nCountInterruptsSmc, nCountInterruptsIde, BIOS_TICK_COUNT, nCountUnusedInterrupts, nCountUnusedInterruptsPic2);



	// Used to start Bochs; now a misnomer as it runs vmlinux
	// argument 0 for hdd and 1 for from CDROM

//#ifndef IS_XBE_CDLOADER
	


	temp = -1; // Nothing Choosed
  	memset(&kernel_config,0,sizeof(CONFIGENTRY));

	// menu actions clear from startCursorY (ClearScreen); start below the system info so it is kept
	VIDEO_ATTR=0xffffffff;
	startCursorY=VIDEO_CURSOR_POSY;

	FlashBIOS ();
#if 0  		
#ifdef MENU

	if(fMbrPresent && fSeenActive) {
		temp = BootMenu(&kernel_config, 0,nActivePartitionIndex, nFATXPresent);
	} else {
		temp = BootMenu(&kernel_config, 1,0, nFATXPresent); 
	}
#endif  

	temp = 3; 
        //printk("We are starting the config %d\n",temp); 
     	StartBios(&kernel_config, nActivePartitionIndex, nFATXPresent,temp);
#endif    
    while(1);   
 


}
