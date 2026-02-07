#include <iostream>
#include <string>
#include <filesystem>
#include <sys/inotify.h>
#include <unistd.h>
#include <cstring>
#include <fstream>
#include <chrono>
#include <thread>
#include <atomic>
#include <csignal>
#include <vector>
#include <algorithm>
#include <curl/curl.h>
#include <sstream>

namespace fs = std::filesystem;

// File to store the most recent screenshot path
const std::string RECENT_FILE = "/tmp/recent_screenshot.txt";

// Gemini API configuration
std::string getGeminiApiKey() {
    const char* key = std::getenv("GEMINI_API_KEY");
    if (key == nullptr) {
        std::cerr << "Error: GEMINI_API_KEY environment variable not set." << std::endl;
        std::cerr << "Please set it with: export GEMINI_API_KEY=your_api_key_here" << std::endl;
        exit(1);
    }
    return std::string(key);
}

const std::string GEMINI_MODEL = "gemini-2.5-flash";
const std::string GEMINI_API_KEY = getGeminiApiKey();
const std::string GEMINI_URL = "https://generativelanguage.googleapis.com/v1beta/models/" + GEMINI_MODEL + ":generateContent?key=" + GEMINI_API_KEY;

// Path to overlay display script (lives next to the binary)
std::string OVERLAY_SCRIPT;

// Common screenshot directories on Linux (most specific first, only first match used)
const std::vector<std::string> WATCH_DIRS = {
    std::string(getenv("HOME")) + "/Pictures/Screenshots",
    std::string(getenv("HOME")) + "/Изображения/Снимки экрана",  // Russian locale
};

std::atomic<bool> running(true);
std::string recentScreenshot;

void signalHandler(int signum) {
    (void)signum;  // Mark as intentionally unused
    std::cout << "\nShutting down screenshot tracker..." << std::endl;
    running = false;
}

bool endsWith(const std::string& str, const std::string& suffix) {
    if (str.length() < suffix.length()) {
        return false;
    }
    return str.compare(str.length() - suffix.length(), suffix.length(), suffix) == 0;
}

bool isImageFile(const std::string& filename) {
    std::string lower = filename;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    
    return endsWith(lower, ".png") || 
           endsWith(lower, ".jpg") || 
           endsWith(lower, ".jpeg") ||
           endsWith(lower, ".webp") ||
           endsWith(lower, ".bmp");
}

// ===================== Base64 Encoder =====================
std::string base64Encode(const std::vector<unsigned char>& data) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((data.size() + 2) / 3) * 4);

    for (size_t i = 0; i < data.size(); i += 3) {
        unsigned int n = (static_cast<unsigned int>(data[i]) << 16);
        if (i + 1 < data.size()) n |= (static_cast<unsigned int>(data[i + 1]) << 8);
        if (i + 2 < data.size()) n |= static_cast<unsigned int>(data[i + 2]);

        encoded += table[(n >> 18) & 0x3F];
        encoded += table[(n >> 12) & 0x3F];
        encoded += (i + 1 < data.size()) ? table[(n >> 6) & 0x3F] : '=';
        encoded += (i + 2 < data.size()) ? table[n & 0x3F] : '=';
    }
    return encoded;
}

// ===================== Curl Write Callback =====================
static size_t curlWriteCallback(void* contents, size_t size, size_t nmemb, std::string* output) {
    size_t totalSize = size * nmemb;
    output->append(static_cast<char*>(contents), totalSize);
    return totalSize;
}

// ===================== MIME Type Detection =====================
std::string getMimeType(const std::string& filepath) {
    std::string lower = filepath;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (endsWith(lower, ".png"))  return "image/png";
    if (endsWith(lower, ".jpg") || endsWith(lower, ".jpeg")) return "image/jpeg";
    if (endsWith(lower, ".webp")) return "image/webp";
    if (endsWith(lower, ".bmp"))  return "image/bmp";
    return "image/png"; // default
}

// ===================== Simple JSON Text Extractor =====================
std::string extractGeminiText(const std::string& json) {
    // Find "text": "..." in the response JSON
    std::string result;
    std::string searchKey = "\"text\"";
    size_t pos = 0;

    while ((pos = json.find(searchKey, pos)) != std::string::npos) {
        pos += searchKey.length();
        // Skip whitespace and colon
        while (pos < json.length() && (json[pos] == ' ' || json[pos] == ':' || json[pos] == '\n')) pos++;
        if (pos >= json.length() || json[pos] != '"') continue;
        pos++; // skip opening quote

        std::string text;
        while (pos < json.length() && json[pos] != '"') {
            if (json[pos] == '\\' && pos + 1 < json.length()) {
                pos++;
                switch (json[pos]) {
                    case 'n': text += '\n'; break;
                    case 't': text += '\t'; break;
                    case '"': text += '"'; break;
                    case '\\': text += '\\'; break;
                    default: text += json[pos]; break;
                }
            } else {
                text += json[pos];
            }
            pos++;
        }
        if (!text.empty()) {
            if (!result.empty()) result += "\n";
            result += text;
        }
    }
    return result.empty() ? "[No response text found in API response]" : result;
}

// ===================== Gemini Vision Analysis =====================
std::string analyzeWithGemini(const std::string& imagePath) {
    // Read image file into memory
    std::ifstream imgFile(imagePath, std::ios::binary);
    if (!imgFile.is_open()) {
        return "Error: Cannot open image file: " + imagePath;
    }
    std::vector<unsigned char> imgData((std::istreambuf_iterator<char>(imgFile)),
                                       std::istreambuf_iterator<char>());
    imgFile.close();

    if (imgData.empty()) {
        return "Error: Image file is empty";
    }

    // Base64 encode the image
    std::string b64Image = base64Encode(imgData);
    std::string mimeType = getMimeType(imagePath);

    // Build JSON payload
    std::string jsonPayload = R"({"contents":[{"parts":[)"
        R"({"text":"Look at this screenshot and tell me what you see. What is happening on screen and what should the user do next? Be concise and helpful."},)"
        R"({"inline_data":{"mime_type":")"
        + mimeType +
        R"(","data":")"
        + b64Image +
        R"("}}]}]})";

    // Initialize curl
    CURL* curl = curl_easy_init();
    if (!curl) {
        return "Error: Failed to initialize curl";
    }

    std::string response;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, GEMINI_URL.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonPayload.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(jsonPayload.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        return std::string("Error: curl request failed: ") + curl_easy_strerror(res);
    }

    // Extract text from Gemini response
    return extractGeminiText(response);
}

// ===================== Desktop Overlay =====================
void showOverlay(const std::string& text) {
    // Write response to temp file to avoid shell escaping issues
    const std::string tmpFile = "/tmp/gemini_response.txt";
    std::ofstream out(tmpFile);
    if (!out.is_open()) {
        std::cerr << "Warning: Could not write overlay text file" << std::endl;
        return;
    }
    out << text;
    out.close();

    // Launch overlay in background (non-blocking)
    std::string cmd = "python3 \"" + OVERLAY_SCRIPT + "\" < \"" + tmpFile + "\" &";
    int ret = system(cmd.c_str());
    if (ret != 0) {
        std::cerr << "Warning: Overlay script failed to launch" << std::endl;
    }
}

void saveRecentScreenshot(const std::string& path) {
    recentScreenshot = path;
    
    // Save to file so other programs can read it
    std::ofstream file(RECENT_FILE);
    if (file.is_open()) {
        file << path;
        file.close();
    }
    
    std::cout << "[NEW SCREENSHOT] " << path << std::endl;

    // Send to Gemini for analysis
    std::cout << "\n[SENDING TO GEMINI...]" << std::endl;
    std::string analysis = analyzeWithGemini(path);
    std::cout << "\n========== GEMINI ANALYSIS ==========" << std::endl;
    std::cout << analysis << std::endl;
    std::cout << "=====================================\n" << std::endl;

    // Show overlay notification on desktop
    showOverlay(analysis);
}

std::string getRecentScreenshot() {
    std::ifstream file(RECENT_FILE);
    std::string path;
    if (file.is_open()) {
        std::getline(file, path);
        file.close();
    }
    return path;
}

void watchDirectory(const std::string& dir) {
    int fd = inotify_init();
    if (fd < 0) {
        std::cerr << "Failed to initialize inotify" << std::endl;
        return;
    }

    // Only watch CLOSE_WRITE — fires once when the file is fully written
    int wd = inotify_add_watch(fd, dir.c_str(), IN_CLOSE_WRITE | IN_MOVED_TO);
    if (wd < 0) {
        std::cerr << "Failed to add watch for: " << dir << std::endl;
        close(fd);
        return;
    }

    std::cout << "Watching: " << dir << std::endl;

    const size_t BUF_LEN = 1024 * (sizeof(struct inotify_event) + 16);
    char buffer[BUF_LEN];

    std::string lastProcessed;  // Dedup: skip if same file fires twice

    fd_set fds;
    struct timeval tv;

    while (running) {
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int ret = select(fd + 1, &fds, nullptr, nullptr, &tv);
        if (ret > 0) {
            ssize_t len = read(fd, buffer, BUF_LEN);
            if (len > 0) {
                ssize_t i = 0;
                while (i < len) {
                    struct inotify_event* event = (struct inotify_event*)&buffer[i];
                    
                    if (event->len > 0) {
                        std::string filename(event->name);
                        
                        if (isImageFile(filename)) {
                            std::string fullPath = dir + "/" + filename;
                            
                            // Skip if we just processed this exact file
                            if (fullPath == lastProcessed) continue;
                            lastProcessed = fullPath;
                            
                            // Small delay to ensure file is fully written
                            std::this_thread::sleep_for(std::chrono::milliseconds(300));
                            
                            if (fs::exists(fullPath)) {
                                saveRecentScreenshot(fullPath);
                            }
                        }
                    }
                    
                    i += sizeof(struct inotify_event) + event->len;
                }
            }
        }
    }

    inotify_rm_watch(fd, wd);
    close(fd);
}

void printUsage() {
    std::cout << "Screenshot Tracker + Gemini AI Analyzer\n\n";
    std::cout << "Usage:\n";
    std::cout << "  ./screenshot_tracker         - Start tracking & auto-analyze with Gemini\n";
    std::cout << "  ./screenshot_tracker --help   - Show this help message\n\n";
    std::cout << "Take a screenshot and the program will automatically:\n";
    std::cout << "  1. Detect the new screenshot\n";
    std::cout << "  2. Send it to Gemini 2.5 Flash\n";
    std::cout << "  3. Print what to do next\n\n";
    std::cout << "Watched directories:\n";
    for (const auto& dir : WATCH_DIRS) {
        if (fs::exists(dir)) {
            std::cout << "  ✓ " << dir << "\n";
        } else {
            std::cout << "  ✗ " << dir << " (not found)\n";
        }
    }
    std::cout << "\nPress Ctrl+C to stop." << std::endl;
}

int main(int argc, char* argv[]) {
    // Only --help is supported
    if (argc > 1) {
        std::string arg = argv[1];
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
    }

    // Set up signal handler for graceful shutdown
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Resolve path to overlay.py (same directory as the binary)
    OVERLAY_SCRIPT = fs::canonical(fs::path(argv[0]).parent_path()) / "overlay.py";
    if (!fs::exists(OVERLAY_SCRIPT)) {
        std::cerr << "Warning: overlay.py not found at " << OVERLAY_SCRIPT << std::endl;
        std::cerr << "Desktop notifications will not work.\n" << std::endl;
    }

    // Initialize curl globally
    curl_global_init(CURL_GLOBAL_DEFAULT);

    std::cout << "=== Screenshot Tracker + Gemini AI ===" << std::endl;
    std::cout << "Model: " << GEMINI_MODEL << std::endl;
    std::cout << "Overlay: " << OVERLAY_SCRIPT << std::endl;
    std::cout << "Take a screenshot and I'll tell you what to do next." << std::endl;
    std::cout << "Press Ctrl+C to stop.\n" << std::endl;

    // Find existing directories to watch
    std::vector<std::thread> watchThreads;
    bool foundDir = false;

    for (const auto& dir : WATCH_DIRS) {
        if (fs::exists(dir)) {
            foundDir = true;
            watchThreads.emplace_back(watchDirectory, dir);
        }
    }

    if (!foundDir) {
        // Create default screenshots directory if none exists
        std::string defaultDir = std::string(getenv("HOME")) + "/Pictures/Screenshots";
        try {
            fs::create_directories(defaultDir);
            std::cout << "Created directory: " << defaultDir << std::endl;
            watchThreads.emplace_back(watchDirectory, defaultDir);
        } catch (const std::exception& e) {
            std::cerr << "Error: No screenshot directory found and couldn't create one.\n";
            std::cerr << "Please create ~/Pictures/Screenshots manually." << std::endl;
            return 1;
        }
    }

    std::cout << "\nWaiting for screenshots..." << std::endl;

    // Wait for all threads
    for (auto& t : watchThreads) {
        if (t.joinable()) {
            t.join();
        }
    }

    curl_global_cleanup();
    return 0;
}
