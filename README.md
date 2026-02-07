# Screenshot Tracker with AI Analysis

## Overview

A real-time filesystem monitoring application that automatically detects newly captured screenshots and provides contextual AI analysis through Google's Gemini API. The system utilizes Linux inotify for efficient file system event monitoring and displays analysis results via a custom desktop overlay notification system.

## Architecture

### Core Components

**screenshot_tracker.cpp**  
C++ implementation using Linux inotify API for filesystem monitoring. Monitors designated screenshot directories and triggers AI analysis pipeline upon detection of new image files. Handles API communication via libcurl and manages subprocess execution for UI overlay display.

**overlay.py**  
Python-based tkinter GUI overlay that renders formatted AI responses. Supports markdown-style text formatting including bold, italic, and list structures. Implements a draggable, always-on-top notification window with configurable positioning and transparency.

## System Requirements

### Dependencies
- GCC/G++ with C++20 support
- libcurl development headers (libcurl4-openssl-dev)
- Python 3.x with tkinter
- POSIX-compliant system with inotify support (Linux)

### Build Tools
- GNU Make
- Standard UNIX utilities (bash, etc.)

## Installation

### 1. Install System Dependencies

```bash
sudo apt-get update
sudo apt-get install -y build-essential libcurl4-openssl-dev python3-tk
```

### 2. Clone Repository

```bash
git clone https://github.com/soulkenHRy/JUST_A_HELPER.git
cd JUST_A_HELPER
```

### 3. Configure API Access

Set your Gemini API key as an environment variable:

```bash
export GEMINI_API_KEY="your_api_key_here"
```

For persistent configuration, add to your shell profile (~/.bashrc or ~/.bash_profile):

```bash
echo 'export GEMINI_API_KEY="your_api_key_here"' >> ~/.bashrc
source ~/.bashrc
```

### 4. Compile

```bash
make
```

The build process produces a single executable: `screenshot_tracker`

## Usage

### Basic Operation

```bash
./screenshot_tracker
```

The application will:
1. Initialize filesystem watchers on screenshot directories
2. Monitor for new image files (PNG, JPG, JPEG, WEBP, BMP)
3. Automatically submit detected screenshots to Gemini API
4. Display analysis results via desktop overlay

### Monitored Directories

Default screenshot locations:
- `~/Pictures/Screenshots`
- `~/Изображения/Снимки экрана` (localized paths)

### Command Line Options

```
./screenshot_tracker --help    Display usage information
./screenshot_tracker           Start monitoring service
```

### Termination

Press `Ctrl+C` to gracefully shutdown the monitoring service.

## Configuration

### Environment Variables

| Variable | Required | Description |
|----------|----------|-------------|
| `GEMINI_API_KEY` | Yes | Google Gemini API authentication key |

### Overlay Configuration

Modify `overlay.py` configuration section to customize:

- `BG_COLOR`: Background color (hex)
- `TEXT_COLOR`: Primary text color (hex)
- `ACCENT_COLOR`: Header and bullet color (hex)
- `FONT_FAMILY`: Font face (default: Ubuntu)
- `FONT_SIZE`: Text size in points
- `OPACITY`: Window transparency (0.0-1.0)
- `POSITION`: Screen position (top-right, top-left, top-center)
- `MAX_HEIGHT_PCT`: Maximum overlay height as percentage of screen
- `MAX_WIDTH_PX`: Maximum overlay width in pixels

## Implementation Details

### File System Monitoring

Uses Linux inotify API with the following event filters:
- `IN_CLOSE_WRITE`: Triggered when file write completes
- `IN_MOVED_TO`: Triggered when file moved into watched directory

Implements deduplication logic to prevent multiple API calls for the same file due to filesystem event coalescing.

### API Communication

HTTP POST requests to Gemini REST API endpoints. Image data is base64-encoded and transmitted as inline data within JSON payload. Response parsing extracts text content from structured JSON response.

### Subprocess Management

Overlay display executed as detached background process to maintain non-blocking operation of the monitoring service. Communication via temporary file to avoid shell escaping complications.

## Development

### Project Structure

```
.
├── screenshot_tracker.cpp    Main application logic
├── overlay.py                Desktop notification UI
├── Makefile                  Build configuration
└── README.md                 Documentation
```

### Building from Source

```bash
make clean    # Remove build artifacts
make          # Compile binary
```

### Debugging

Compile with debug symbols:

```bash
g++ -std=c++20 -g -Wall -Wextra -o screenshot_tracker screenshot_tracker.cpp -pthread -lcurl
```

Run under GDB:

```bash
gdb ./screenshot_tracker
```

## Technical Specifications

### Performance Characteristics

- Event detection latency: < 100ms (inotify kernel notification)
- API response time: 2-5 seconds (network dependent)
- Memory footprint: ~5MB resident (excluding Python overlay)
- CPU usage: < 1% idle, 5-10% during analysis

### Concurrency Model

Multi-threaded architecture with one monitoring thread per watched directory. Main thread handles signal processing and subprocess management. All threads synchronized via atomic flag for graceful shutdown.

### Security Considerations

- API key stored in environment variable (not in source)
- No credential logging or persistence
- Temporary files written to /tmp with process-local naming
- No network communication beyond Gemini API endpoints

## Known Limitations

- Linux-specific (requires inotify)
- Single-user operation model
- No support for remote filesystems
- Overlay requires X11 display server

## Troubleshooting

### Binary fails to start
Ensure GEMINI_API_KEY environment variable is set.

### Screenshots not detected
Verify screenshot directory exists and has read permissions. Check terminal output for watched directory list.

### Overlay does not appear
Confirm Python tkinter is installed. Verify DISPLAY environment variable is set correctly for X11.

### Multiple API calls per screenshot
Check that only one instance of the application is running. Filesystem event deduplication should prevent this under normal circumstances.

## License

This software is provided as-is for educational and research purposes.

## Author

Development and maintenance by soulkenHRy.

## Version

Current release: 1.0.0  
Build date: 2026-02-07
