#----------------------------- User configuration -----------------------------

# Common settings
#------------------------

# How you're loading your module. Used to determine how to find the target module. (AsRtld/Module/Kip)
LOAD_KIND := Module

# Program you're targetting. Used to determine where to deploy your files.
PROGRAM_ID := 0100F43008C44000

# Optional path to copy the final ELF to, for convenience.
ELF_EXTRACT :=

# Python command to use. Must be Python 3.4+.
PYTHON := python3

# JSON to use to make .npdm
NPDM_JSON := application.json

# Additional C/C++ flags to use.
C_FLAGS := 
CXX_FLAGS := -Wno-non-c-typedef-for-linkage

# AsRtld settings
#------------------------

# Path to the SD card. Used to mount and deploy files on SD, likely with hekate UMS.
# Set it before using `make deploy-sd`.
MOUNT_PATH :=

# Module settings
#------------------------

# Settings for deploying over FTP. Used by the deploy-ftp.py script.
# Set FTP_IP to your console's address before using `make deploy-ftp`.
FTP_IP :=
FTP_PORT := 5000
FTP_USERNAME := anonymous
FTP_PASSWORD :=

# Settings for deploying to Ryu. Used by the deploy-ryu.sh script.
# Set it to your Ryujinx data folder before using `make deploy-ryu`.
RYU_PATH :=
