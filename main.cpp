#define MINIAUDIO_IMPLEMENTATION

#include <iostream>
#include <filesystem>
#include <linux/input-event-codes.h>
#include <vector>
#include <string>
#include <atomic>

#include <libevdev/libevdev.h>

#include <sys/ioctl.h>
#include <paths.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>

#include "miniaudio.h"
namespace fs = std::filesystem;

std::atomic<bool> shutdown{false};
void exit_handler(int s);
void setupHandler();

std::vector<fs::path>         getDevicePaths();
std::vector<fs::path>         getMouseAndKeyboardDevicePaths();
std::vector<struct libevdev*> getMouseAndKeyboardDevices();

bool        isMouse(struct libevdev* dev);
bool        isKeyboard(struct libevdev* dev);
bool        isMouseEvent(struct input_event* ev);
bool        isKeyboardEvent(struct input_event* ev);
std::string getEventName(struct input_event* ev);

int run(std::vector<struct libevdev*> &devs, std::string &keyboardFile, std::string &mouseFile);
void cleanup(std::vector<struct libevdev*> &devs);


void usage(std::string s)
{
    std::cerr << "Usage: " << s << "[-k keyboardSoundFile] [-m mouseSoundFile]\n";
}
// ********************************************************* //
int main(int argc, char* argv[])
{
    setupHandler();

    // Option handling from command line.
    int opt;
    std::string keyboardFile{""};
    std::string mouseFile{""};
    while( (opt = getopt(argc, argv, "k:m:")) != -1 )
    {
        switch(opt)
        {
            case 'k':
                keyboardFile = fs::canonical(fs::path(optarg)).string();
                break;

            case 'm':
                mouseFile = fs::canonical(fs::path(optarg)).string();
                break;

            default:
                usage(argv[0]);
                return(-1);
                break;
        }
    }

    if(!(fs::exists(keyboardFile) && fs::exists(mouseFile)))
    {
        std::cout << "No sound file given." << std::endl;
	usage(argv[0]);
        return(-1);
    }

    // find device files.
    std::vector<struct libevdev*> devs = getMouseAndKeyboardDevices();
    std::cout << "Found: " << devs.size() << " devices" << std::endl;

    // Quit if we found none.
    if(devs.size() == 0)
    {
        std::cout << "No devices found. Exiting..." << std::endl;
        return(-1);
    }

    run(devs, keyboardFile, mouseFile);
    cleanup(devs);

    std::cout << "Shutdown complete." << std::endl;
}

// ********************************************************* //
std::vector<fs::path> getDevicePaths()
{
    std::vector<fs::path> devices;

    fs::path devPath{"/dev/input/"};

    // Scan device directory.
    for(const fs::directory_entry &e : fs::directory_iterator(devPath))
    {
        // Make sure its an event file.
        if(e.path().filename().string().find("event") != std::string::npos)
        {
            // Make sure its actually a device file.
            if(e.is_block_file() || e.is_character_file())
            {
                std::string s{fs::canonical(e.path())};
                devices.push_back(fs::path{s});
            }
        }
    }

    return devices;
}

// ********************************************************* //
std::vector<fs::path> getMouseAndKeyboardDevicePaths()
{
    std::vector<fs::path> devicePaths = getDevicePaths();
    std::vector<fs::path> devices;
    int fd;
    int rc;

    struct libevdev *dev = nullptr;

    for(const fs::path p : devicePaths)
    {
        fd = open(p.string().c_str(), O_RDONLY | O_NONBLOCK);
        if( fd < 0 )
        {
            close(fd);
        }

        if(libevdev_new_from_fd(fd, &dev) == 0)
        {
            if(isMouse(dev) || isKeyboard(dev))
            {
                devices.push_back(p);
            }
            libevdev_free(dev);
        }
        else
        {
            std::cout << "Something went wrong Device: " << p.string() << std::endl;
        }
    }
    return devices;
}

// ********************************************************* //
std::vector<struct libevdev*> getMouseAndKeyboardDevices()
{
    std::vector<fs::path> devicePaths = getDevicePaths();
    std::vector<struct libevdev*> deviceFds;
    int fd;
    int rc;

    struct libevdev *dev = nullptr;

    // Iterate over the device paths and check if they are mice or keyboards.
    for(const fs::path p : devicePaths)
    {
        fd = open(p.string().c_str(), O_RDONLY | O_NONBLOCK);
        if( fd < 0 )
        {
            close(fd);
        }

        if(libevdev_new_from_fd(fd, &dev) == 0)
        {
            if(isMouse(dev) || isKeyboard(dev))
            {
                // Keep them if they are what we want.
                deviceFds.push_back(dev);
            }
            else
            {
                // Close them if they are not what we want.
                libevdev_free(dev);
            }
        }
        else
        {
            std::cout << "Something went wrong Device: " << p.string() << std::endl;
        }
    }
    return deviceFds;
}

// ********************************************************* //
bool isMouse(struct libevdev* dev)
{
    bool hasRelAxes = libevdev_has_event_code(dev, EV_REL, REL_X) &&
                      libevdev_has_event_code(dev, EV_REL, REL_Y);
    bool hasLeftBtn = libevdev_has_event_code(dev, EV_KEY, BTN_LEFT);
    bool hasAbsAxes = libevdev_has_event_type(dev, EV_ABS);

    return hasRelAxes && hasLeftBtn && !hasAbsAxes;
}

// ********************************************************* //
bool isMouseEvent(struct input_event* ev)
{
    std::string eventType{""};
    if(libevdev_event_is_code(ev, EV_KEY, BTN_LEFT))
    {
        eventType = "MOUSE_BUTTON_LEFT";
        return true;
    }
    else if(libevdev_event_is_code(ev, EV_KEY, BTN_RIGHT))
    {
        eventType = "MOUSE_BUTTON_LEFT";
        return true;
    }
    else
    {
        return false;
    }
}

// ********************************************************* //
bool isKeyboardEvent(struct input_event* ev)
{
    return libevdev_event_is_type(ev, EV_KEY) && (ev->code < BTN_MISC || ev->code >= KEY_OK);
}

// ********************************************************* //
bool isKeyboard(struct libevdev *dev)
{
    if (!libevdev_has_event_type(dev, EV_KEY))
    {
        return false;
    }

    // Check that all standard letter keys (A-Z) are supported
    // Note: In linux/input-event-codes.h, keys are ordered by QWERTY layout, not alphabetically
    const int requiredKeys[] = {
        KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T, KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,
        KEY_A, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K, KEY_L,
        KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M
    };

    for (int key : requiredKeys)
    {
        if (!libevdev_has_event_code(dev, EV_KEY, key))
        {
            return false;
        }
    }

    return true;
}

// ********************************************************* //
std::string getEventName(struct input_event* ev)
{
    std::string name = libevdev_event_code_get_name(ev->type, ev->code);

    return name;
}

// ********************************************************* //
int run(std::vector<struct libevdev*> &devs, std::string &keyboardFile, std::string &mouseFile)
{
    ma_result result;
    ma_engine engine;

    result = ma_engine_init(nullptr, &engine);

    if(result != MA_SUCCESS)
    {
        std::cout << "Failed to initialize ma_engine" << std::endl;
        return(-1);
    }
    struct input_event ev;

    // Do better signal handling here.
    while(!shutdown)
    {
        // Poll devices.
        for( auto &d : devs )
        {
            int rc = libevdev_next_event(d, LIBEVDEV_READ_FLAG_NORMAL, &ev);

            // Check for success then check if event is initial press only.
            if((rc == LIBEVDEV_READ_STATUS_SUCCESS) && (ev.value == 1))
            {
                if(isKeyboardEvent(&ev))
                {
                    // Don't be a keylogger.
                    //std::cout << readCount <<": A device was read from device:" << getEventName(&ev) << std::endl;
                    ma_engine_play_sound(&engine, keyboardFile.c_str(), nullptr);
                }

                if(isMouseEvent(&ev))
                {
                    // Don't be a keylogger.
                    //std::cout << readCount <<": A device was read from device:" << getEventName(&ev) << std::endl;
                    ma_engine_play_sound(&engine, mouseFile.c_str(), nullptr);
                }
            }
        }
    }

    ma_engine_uninit(&engine);

    return(0);
}

void setupHandler()
{
    // Register handler to delete everything correctly.
    struct sigaction sigIntHandler;
    sigIntHandler.sa_handler = exit_handler;
    sigemptyset(&sigIntHandler.sa_mask);
    sigIntHandler.sa_flags = 0;
    sigaction(SIGINT, &sigIntHandler, nullptr);
}

// ********************************************************* //
void exit_handler(int s)
{
    shutdown.store(true);
}

// ********************************************************* //
void cleanup(std::vector<struct libevdev*> &devs)
{
    // free libevdev strucs and close fds.
    for(auto* d : devs)
    {
        if(d == nullptr)
        {
            continue;
        }

        int fd = libevdev_get_fd(d);
        libevdev_free(d);
        if(fd >= 0)
        {
            close(fd);
        }
    }
}

// ********************************************************* //
