/*-----------------------------------------------------------------

 Copyright (C) 2010  Dave "WinterMute" Murphy

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

------------------------------------------------------------------*/

#include <nds.h>
#include <nds/fifocommon.h>
#include <fat.h>
#include <limits.h>

#include <stdio.h>
#include <stdarg.h>
#include <string>
#include <vector>

#include <easysave/ini.hpp>

#include "nds_loader_arm9.h"
#include "nitrofs.h"
#include "../../../retail/arm9/include/firm.h"

using namespace std;

static bool debug = false;

static inline int dbg_printf( const char* format, ... )
{
	if(!debug) return 0;
	
	static FILE * debugFile;
	debugFile = fopen ("fat:/NDSBTSRPHB.LOG","a");
	if(!debugFile) return 0;
	
	va_list args;
    va_start( args, format );
    int ret = vprintf( format, args );
	ret = vfprintf(debugFile, format, args );
	va_end(args);
	
	fclose (debugFile);
	
    return ret;
}

//---------------------------------------------------------------------------------
void dopause() {
//---------------------------------------------------------------------------------
	iprintf("Press start...\n");
	while(1) {
		scanKeys();
		if(keysDown() & KEY_START)
			break;
		swiWaitForVBlank();
	}
	scanKeys();
}

static off_t getFileSize(const char* path) {
	FILE* fp = fopen(path, "rb");
	off_t fsize = 0;
	if (fp) {
		fseek(fp, 0, SEEK_END);
		fsize = ftell(fp);
		if (!fsize) fsize = 0;
		fclose(fp);
	}
	return fsize;
}

static int language;
static int dsiMode;
static bool boostVram;
static int consoleModel;
static bool soundFreq;

static std::string ndsPath;
static std::string homebrewArg;
static std::string ramDrivePath;

static u32 ramDiskSize = 0;

// Whether both programs, and what they have for the DSi, are in the file and go to where a program can be: they are loaded to wherever its header says
static bool programThere(const char* path) {
	FILE* file = fopen(path, "rb");
	if (!file) return false;
	u32 header[0x200/4] = {0};
	bool good = fread(header, 1, sizeof(header), file) >= 0x40;
	fseek(file, 0, SEEK_END);
	const u32 size = ftell(file);
	fclose(file);
	const int parts = (header[0x10/4] & BIT(17)) ? 4 : 2;
	for (int i = 0; i < parts && good; i++) {
		const u32* const part = &header[((i < 2 ? 0x20 : 0x1A0)+i*0x10)/4];	// in the file, start, in memory, length
		const u32 from = part[2];
		const u32 end = from < 0x03000000 ? 0x02FF0000 : 0x03810000;
		good = part[0] <= size && part[3] <= size-part[0] && (part[3] == 0 || (from >= 0x02000000 && from < end && part[3] <= end-from));
	}
	return good && (header[0x2C/4] || header[0x3C/4]);
}

static bool ends(const string& name, const char* with) {
	return name.size() >= strlen(with) && strcasecmp(name.c_str() + name.size() - strlen(with), with) == 0;
}

static void notStarted(void) {
	if (!debug) consoleDemoInit();
	iprintf("The program's file can't\nbe read.\n");
}

void runFile(string filename, string fullPath, string homebrewArg, string ramDiskFilename, u32 ramDiskSize, string srParamsFilePath, const char* patchOffsetCacheFilePath, u32 cfgSize, int language, int dsiMode, bool boostVram, int consoleModel, bool soundFreq, u32 srTid1, u32 srTid2) {
	static char filePath[256+1024];

	if (!getcwd (filePath, 256)) filePath[0] = 0;
	int pathLen = strlen (filePath);
	vector<char*> argarray;
	
	if(debug) dopause();
	
	if ( ends(filename, ".argv") && ramDiskSize == 0) {
		FILE *argfile = fopen(filename.c_str(),"rb");
		static char str[PATH_MAX];
		char *pstr;
		const char seps[]= "\n\r\t ";

		for( int lines = 0; argfile && lines < 256 && argarray.size() < 256 && fgets(str, PATH_MAX, argfile); lines++ ) {
			// Find comment and end string there
			if( (pstr = strchr(str, '#')) )
				*pstr= '\0';

			// Tokenize arguments
			pstr= strtok(str, seps);

			while( pstr != NULL ) {
				argarray.push_back(strdup(pstr));
				pstr= strtok(NULL, seps);
			}
		}
		fclose(argfile);
		if (argarray.empty()) return notStarted();
		filename = argarray.at(0);
		fullPath = filename;
	} else {
		argarray.push_back(strdup(filename.c_str()));
	}
	
	if (homebrewArg != "") {
		argarray.push_back((char*)homebrewArg.c_str());
	}

	int romFileType = -1;
	bool romIsCompressed = false;
	if ((ends(ramDiskFilename, ".gen"))
	 || (ends(ramDiskFilename, ".md")))
	{
		romFileType = 0;
		romIsCompressed = ((ends(ramDiskFilename, ".lz77.gen"))
						|| (ends(ramDiskFilename, ".lz77.md")));
	}
	else if ((ends(ramDiskFilename, ".smc"))
		  || (ends(ramDiskFilename, ".sfc")))
	{
		romFileType = 1;
		romIsCompressed = ((ends(ramDiskFilename, ".lz77.smc"))
						|| (ends(ramDiskFilename, ".lz77.sfc")));
	}
	else if (ends(ramDiskFilename, ".sms"))
	{
		romFileType = 2;
		romIsCompressed = (ends(ramDiskFilename, ".lz77.sms"));
	}
	else if (ends(ramDiskFilename, ".gg"))
	{
		romFileType = 3;
		romIsCompressed = (ends(ramDiskFilename, ".lz77.gg"));
	}
	else if (ends(ramDiskFilename, ".pce"))
	{
		romFileType = 4;
		romIsCompressed = (ends(ramDiskFilename, ".lz77.pce"));
	}

	if ((!ends(filename, ".nds")
	  && !ends(filename, ".dsi")
	  && !ends(filename, ".ids")
	  && !ends(filename, ".srl")
	  && !ends(filename, ".app"))
	|| argarray.size() == 0) {
		dbg_printf("no nds file specified\n");
		notStarted();
	} else if (!programThere(fullPath.c_str()) || strlen(argarray.at(0)) >= sizeof(filePath)-256) {
		notStarted();
	} else {
		char *name = argarray.at(0);
		strcpy (filePath + pathLen, name);
		free(argarray.at(0));
		argarray.at(0) = filePath;
		dbg_printf("Running %s with %d parameters\n", argarray[0], argarray.size());
		int err = runNdsFile (fullPath.c_str(), ramDiskFilename.c_str(), "fat:/snemul.cfg", ramDiskSize, srParamsFilePath.c_str(), patchOffsetCacheFilePath, cfgSize, romFileType, romIsCompressed, argarray.size(), (const char **)&argarray[0], language, dsiMode, boostVram, consoleModel, soundFreq, srTid1, srTid2);
		dbg_printf("Start failed. Error %i\n", err);
		notStarted();

	}
}

/*void getSFCG_ARM9() {
	dbg_printf( "SCFG_ROM ARM9 %x\n", REG_SCFG_ROM ); 
	dbg_printf( "SCFG_CLK ARM9 %x\n", REG_SCFG_CLK ); 
	dbg_printf( "SCFG_EXT ARM9 %x\n", REG_SCFG_EXT ); 
}

void getSFCG_ARM7() {
	
	dbg_printf( "SCFG_ROM ARM7\n" );

	nocashMessage("fifoSendValue32(FIFO_USER_01,MSG_SCFG_ROM);\n");	
	fifoSendValue32(FIFO_USER_01,(long unsigned int)&REG_SCFG_ROM);	
		  
	dbg_printf( "SCFG_CLK ARM7\n" );
	
	nocashMessage("fifoSendValue32(FIFO_USER_01,MSG_SCFG_CLK);\n");	
	fifoSendValue32(FIFO_USER_01,(long unsigned int)&REG_SCFG_CLK);
	
	dbg_printf( "SCFG_EXT ARM7\n" );
	
	nocashMessage("fifoSendValue32(FIFO_USER_01,MSG_SCFG_EXT);\n");	
	fifoSendValue32(FIFO_USER_01,(long unsigned int)&REG_SCFG_EXT);

}

static void myFIFOValue32Handler(u32 value,void* data)
{
	dbg_printf( "ARM7 data %x\n", value );
}*/

std::string ReplaceAll(std::string str, const std::string& from, const std::string& to) {
    size_t start_pos = 0;
    while((start_pos = str.find(from, start_pos)) != std::string::npos) {
        str.replace(start_pos, from.length(), to);
        start_pos += to.length(); // Handles case where 'to' is a substring of 'from'
    }
    return str;
}

int main( int argc, char **argv) {
	fifoSendValue32(FIFO_PM, PM_REQ_SLEEP_DISABLE);

    //consoleDemoInit();

	// No! broke no$gba compatibility
	//REG_SCFG_CLK = 0x85;

    //iprintf("fat init ...");    

	if (fatMountSimple("fat", get_io_dsisd())) {
    	nocashMessage("fat inited");

  		easysave::ini config_file("fat:/_nds/nds-bootstrap.ini");

        // REG_SCFG_CLK = 0x80;
		//REG_SCFG_EXT = 0x83000000; // NAND/SD Access

		debug = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "DEBUG", "0").c_str(), NULL, 0);
		if (debug)
			consoleDemoInit();

		std::string	bootstrapPath = argv[0];
        std::string	substr = "sd:/";
        if(strncmp(bootstrapPath.c_str(), substr.c_str(), substr.size()) == 0) bootstrapPath = ReplaceAll(bootstrapPath, "sd:/", "fat:/");

		nitroFSInit(bootstrapPath.c_str());

		firmFolder("fat:/_nds");
		firmFolder("fat:/_nds/nds-bootstrap");
		firmFolder("fat:/_nds/nds-bootstrap/patchOffsetCache");

		if ((bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "RESETSLOT1", "0").c_str(), NULL, 0)) {
			if(REG_SCFG_MC == 0x11) { 
				iprintf("Please insert a cartridge...\n");
				do { swiWaitForVBlank(); } 
				while (REG_SCFG_MC == 0x11);
			}
			fifoSendValue32(FIFO_USER_04, 1);
		}

		// Language
		language = strtol(config_file.fetch("NDS-BOOTSTRAP", "LANGUAGE", "-1").c_str(), NULL, 0);
		if (language < -1) language = -1;

		// DSi Mode
		dsiMode = strtol(config_file.fetch("NDS-BOOTSTRAP", "DSI_MODE", "0").c_str(), NULL, 0);

		if (dsiMode>0 || (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "BOOST_CPU", "0").c_str(), NULL, 0)) {	
			dbg_printf("CPU boosted\n");
			//REG_SCFG_CLK |= 0x1;
		} else {
			REG_SCFG_CLK = 0x80;
			fifoSendValue32(FIFO_USER_07, 1);
		}

		boostVram = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "BOOST_VRAM", "0").c_str(), NULL, 0);
		if (dsiMode>0 || boostVram) {	
			dbg_printf("VRAM boosted\n");
		}

		// Console model
		consoleModel = strtol(config_file.fetch("NDS-BOOTSTRAP", "CONSOLE_MODEL", "0").c_str(), NULL, 0);

		// Sound/Mic frequency
		soundFreq = (bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "SOUND_FREQ", "0").c_str(), NULL, 0);

		fifoSendValue32(FIFO_USER_03, 1);
		fifoWaitValue32(FIFO_USER_05);
		for (int i = 0; i < 30; i++) { swiWaitForVBlank(); }

		if (0 != argc ) {
			dbg_printf("arguments passed\n");
			int i;
			for (i=0; i<argc; i++ ) {
				if (argv[i]) printf("[%d] %s\n", i, argv[i]);
			}
			dbg_printf("\n");
		} else {
			dbg_printf("No arguments passed!\n");
		}

		if ((bool)strtol(config_file.fetch("NDS-BOOTSTRAP", "LOGGING").c_str(), NULL, 0)) {
			FILE * loggingFile = fopen ("fat:/NDSBTSRP.LOG","w");
			if (loggingFile) fprintf(loggingFile, "LOGGING MODE\n");
			fclose (loggingFile);

			// Create a big file (minimal sdengine libfat cannot append to a file)
			loggingFile = fopen("fat:/NDSBTSRP.LOG", "a");
			for (int i = 0; loggingFile && i < 1000; i++) {
				fprintf(loggingFile, "                                                                                                                                          \n");
			}

			fclose(loggingFile);
		} else {
			remove ("fat:/NDSBTSRP.LOG");
		}

		ndsPath = (config_file.fetch("NDS-BOOTSTRAP", "NDS_PATH"));
        if(strncmp(ndsPath.c_str(), substr.c_str(), substr.size()) == 0)
			ndsPath = ReplaceAll(ndsPath, "sd:/", "fat:/");

		homebrewArg = (config_file.fetch("NDS-BOOTSTRAP", "HOMEBREW_ARG"));
		if (homebrewArg != "") {
			if(strncmp(homebrewArg.c_str(), substr.c_str(), substr.size()) == 0)
				homebrewArg = ReplaceAll(homebrewArg, "sd:/", "fat:/");
		}

		ramDrivePath = (config_file.fetch("NDS-BOOTSTRAP", "RAM_DRIVE_PATH"));
		if (ramDrivePath != "") {
			if(strncmp(ramDrivePath.c_str(), substr.c_str(), substr.size()) == 0)
				ramDrivePath = ReplaceAll(ramDrivePath, "sd:/", "fat:/");
		}

		std::string	romfolder = ndsPath;
		while (!romfolder.empty() && romfolder[romfolder.size()-1] != '/') {
			romfolder.resize(romfolder.size()-1);
		}
		chdir(romfolder.c_str());

		std::string	filename = ndsPath;
		const size_t last_slash_idx = filename.find_last_of("/");
		if (std::string::npos != last_slash_idx)
		{
			filename.erase(0, last_slash_idx + 1);
		}

		if (ramDrivePath.size() > (substr.size()+1)) {
			ramDiskSize = getFileSize(ramDrivePath.c_str());
			if (ramDiskSize > 0) {
				chdir("fat:/");	// Change directory to root for RAM disk usage
			}
		}

		u32 cfgSize = getFileSize("fat:/snemul.cfg");
		if (cfgSize > 0x8000) cfgSize = 0;	// (no settings of an emulator: the second processor would read all of it before the start)

		dbg_printf("Running %s\n", ndsPath.c_str());
		if (ramDiskSize > 0) {
			dbg_printf("RAM disk: %s\n", ramDrivePath.c_str());
			dbg_printf("RAM disk size: %x\n", ramDiskSize);
		}

		std::string srParamsFilePath = "fat:/_nds/nds-bootstrap/softResetParams.bin";
	
		if (getFileSize(srParamsFilePath.c_str()) < 0x10) {
			u32 buffer = 0xFFFFFFFF;

			FILE* srParamsFile = fopen(srParamsFilePath.c_str(), "wb");
			if (srParamsFile) {
				fwrite(&buffer, sizeof(u32), 1, srParamsFile);
				fseek(srParamsFile, 0x10 - 1, SEEK_SET);
				fputc('\0', srParamsFile);
				firmClose(srParamsFile, srParamsFilePath.c_str());
			}
		}

		bool tidCrcFromSrParams = false;
		char romTid[5] = {0};
		u16 headerCRC = 0;

		if (FILE* srParamsFile = fopen(srParamsFilePath.c_str(), "rb")) {
			u32 buffer = 0xFFFFFFFF;
			fread(&buffer, sizeof(u32), 1, srParamsFile);
			tidCrcFromSrParams = (buffer != 0xFFFFFFFF);
			if (tidCrcFromSrParams) {
				fread(romTid, 1, 4, srParamsFile);
				fread(&headerCRC, sizeof(u16), 1, srParamsFile);
			}
			fclose(srParamsFile);
		}

		if (!tidCrcFromSrParams) {
			FILE* ndsFile = fopen(ndsPath.c_str(), "rb");
			if (ndsFile) {
				fseek(ndsFile, 0xC, SEEK_SET);
				fread(romTid, 1, 4, ndsFile);
				fseek(ndsFile, 0x15E, SEEK_SET);
				fread(&headerCRC, sizeof(u16), 1, ndsFile);
				fclose(ndsFile);
			}
		}

		// Fix blank TID, and letters that can not be in a file's name
		const bool blank = romTid[0] == 0;
		for (int i = 0; i < 4; i++) {
			if (blank || !isalnum((unsigned char)romTid[i])) romTid[i] = '#';
		}

		char patchOffsetCacheFilePath[64];
		sprintf(patchOffsetCacheFilePath, "fat:/_nds/nds-bootstrap/patchOffsetCache/%s-%04X.bin", romTid, headerCRC);
		if (access(patchOffsetCacheFilePath, F_OK) != 0) {
			char buffer[0x200] = {0};

			FILE* patchOffsetCacheFile = fopen(patchOffsetCacheFilePath, "wb");
			if (patchOffsetCacheFile) {
				fwrite(buffer, 1, sizeof(buffer), patchOffsetCacheFile);
				firmClose(patchOffsetCacheFile, patchOffsetCacheFilePath);
			}
		}

		u32 srBackendId[2] = {0};
		FILE* srBackendBin = fopen("fat:/_nds/nds-bootstrap/srBackendId.bin", "rb");
		if (srBackendBin) {
			fread(&srBackendId, sizeof(u32), 2, srBackendBin);
			fclose(srBackendBin);
		}

		runFile(filename, ndsPath, homebrewArg, ramDrivePath, ramDiskSize, srParamsFilePath, patchOffsetCacheFilePath, cfgSize, language, dsiMode, boostVram, consoleModel, soundFreq, srBackendId[0], srBackendId[1]);
	} else {
		consoleDemoInit();
		iprintf("SD init failed!\n");
	}

	while(1) { swiWaitForVBlank(); }
}