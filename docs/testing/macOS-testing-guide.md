# QtDMM macOS Testing Guide

Thank you for helping test QtDMM on macOS! This guide will walk you through the testing process and help provide structured feedback to the development team.

## Getting Started

### Prerequisites
- A Mac running macOS 13 or newer
- The latest QtDMM `.dmg` file (from [latest release](https://github.com/qtdmm/QtDMM/releases/latest) or [macOS workflow](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-mac-platform.yml))
- Optional: A digital multimeter with USB connectivity (serial or HID)

### Installation
1. Download the QtDMM `.dmg` file
2. Open the file and drag QtDMM.app to your Applications folder
3. First time launch:
   - Right-click on QtDMM.app and select "Open"
   - If Gatekeeper blocks it, click "Open Anyway"
   - Alternatively, run: `xattr -cr /Applications/QtDMM.app`

## System Information
Please include this information in your testing report:
- macOS version (e.g., 13.4.1)
- Mac model (e.g., MacBook Pro 14" 2023, M2 Pro)
- Architecture (Apple Silicon or Intel)
- Display type (e.g., Retina, external monitor)
- System theme (Light/Dark mode)

## Testing Areas

### 1. Installation and Startup
- [ ] First start through Gatekeeper (*Open Anyway* or `xattr`)
- [ ] App launches successfully
- [ ] Menus work correctly (Settings, About, Quit)
- [ ] Keyboard shortcuts work (Cmd instead of Ctrl)
- [ ] Light and dark mode display correctly
- [ ] Retina display rendering (sharp text, icons, LCD/analog designs)

### 2. Basic UI Elements
- [ ] All buttons and controls respond as expected
- [ ] Settings dialog opens and functions
- [ ] About dialog displays correctly
- [ ] Log... menu option generates and shows logs

### 3. Device Testing
#### Without Hardware
- [ ] *Add device → Simulated* creates a working meter

#### USB Serial Devices
- [ ] Connect a meter with USB serial (FTDI, CH340, CP210x, PL2303)
- [ ] The `/dev/cu.…` port appears in device list
- [ ] Meter readings are accurate

#### USB-HID Devices
- [ ] Connect a meter with USB-HID (UNI-T UT-D04, WCH CH9325, Hoitek)
- [ ] Device is found and recognized
- [ ] Meter readings are accurate

#### Device Assistant
- [ ] *Add device* assistant finds connected cables/meters

### 4. Recording and Files
- [ ] Record data successfully
- [ ] Stop recording works
- [ ] Export data as CSV
- [ ] Export data as Excel
- [ ] Export data as OpenDocument
- [ ] Load a recording successfully
- [ ] Projects: create new project
- [ ] Projects: open existing project
- [ ] Drag and drop files into projects
- [ ] Export/import projects as files
- [ ] *Open folder* opens Finder in correct location
- [ ] Print functionality works
- [ ] Export image as PNG
- [ ] Export image as SVG
- [ ] Export image as PDF

### 5. Network Features
- [ ] SCPI server starts successfully (Settings → SCPI)
- [ ] Server is discoverable via Bonjour/mDNS from another machine
- [ ] VXI-11 connection works with NI-VISA or pyvisa
- [ ] HiSLIP connection works with NI-VISA or pyvisa
- [ ] macOS firewall prompt appears when server starts

### 6. Sound Features
- [ ] Alarm sounds play for limit tests

### 7. Update Process (Development Builds Only)
- [ ] Update banner appears
- [ ] *Install* button downloads new `.dmg`
- [ ] QtDMM.app is replaced successfully
- [ ] App restarts after update

## Reporting Your Results

Please provide feedback in a GitHub comment with the following structure:

### System Information
- macOS version: [e.g., 13.4.1]
- Mac model: [e.g., MacBook Pro 14" 2023]
- Architecture: [Apple Silicon/Intel]
- Display: [e.g., Retina, 14.2" 3024x1964]
- Theme: [Light/Dark]

### What Worked
- [List features that worked correctly]

### Issues Found
- [List any problems encountered]
  - Issue description: [Detailed description]
  - Steps to reproduce: [Step-by-step instructions]
  - Expected behavior: [What should happen]
  - Actual behavior: [What actually happened]
  - Screenshots/logs: [Attach if available]

### Additional Comments
[Any other observations or suggestions]

## Troubleshooting

### Common Issues
1. **App won't open**: Try `xattr -cr /Applications/QtDMM.app`
2. **Device not detected**: Check cable connections and try different USB ports
3. **Export fails**: Ensure you have write permissions to the destination folder

### Getting Logs
1. From the menu, select "Log..."
2. Save the log file and attach it to your report

## Thank You!

Your testing helps ensure QtDMM works reliably on macOS. Even a brief report of "everything worked fine" is valuable feedback!
