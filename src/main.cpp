// PS4 Clip Manager v0.2: sandbox escape (libjbc) + clip list
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>

#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#include "../../_common/graphics.h"
#include "../../_common/log.h"
#include "controller.h"
#include "libjbc.h"

#define FRAME_WIDTH 1920
#define FRAME_HEIGHT 1080
#define FRAME_DEPTH 4

#define CLIP_ROOT "/user/av_contents/video"
#define ROW_H 56
#define LIST_TOP 230
#define VISIBLE_ROWS 12

std::stringstream debugLogStream;

struct Clip
{
    std::string path;
    std::string name;
    std::string game;
    long long size;
};

static std::vector<Clip> g_clips;
static int g_scanErr = 0;
static int g_jbGet = -99, g_jbJail = -99, g_jbSet = -99;

static void do_jailbreak()
{
    jbc_cred cred;
    memset(&cred, 0, sizeof(cred));
    g_jbGet = jbc_get_cred(&cred);
    g_jbJail = jbc_jailbreak_cred(&cred);
    g_jbSet = jbc_set_cred(&cred);
}

static std::string game_of(const std::string &dir)
{
    size_t p1 = dir.find_last_of('/');
    if (p1 == std::string::npos) return "?";
    std::string up = dir.substr(0, p1);
    size_t p2 = up.find_last_of('/');
    if (p2 == std::string::npos) return "?";
    return up.substr(p2 + 1);
}

static void scan(const std::string &dir, int depth)
{
    DIR *d = opendir(dir.c_str());
    if (!d)
    {
        if (depth == 0) g_scanErr = errno ? errno : -1;
        return;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL)
    {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        std::string full = dir + "/" + n;
        struct stat st;
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode))
        {
            if (depth < 5) scan(full, depth + 1);
        }
        else if (n.size() > 4 && n.compare(n.size() - 4, 4, ".mp4") == 0)
        {
            Clip c;
            c.path = full;
            c.name = n;
            c.game = game_of(dir);
            c.size = st.st_size;
            g_clips.push_back(c);
        }
    }
    closedir(d);
}

static bool newer_first(const Clip &a, const Clip &b)
{
    return a.name > b.name;
}

int main()
{
    setvbuf(stdout, NULL, _IONBF, 0);

    do_jailbreak();

    auto scene = new Scene2D(FRAME_WIDTH, FRAME_HEIGHT, FRAME_DEPTH);
    if (!scene->Init(0xC000000, 2))
    {
        DEBUGLOG << "Failed to initialize 2D scene";
        for (;;);
    }

    auto controller = new Controller();
    if (!controller->Init(-1))
    {
        DEBUGLOG << "Failed to initialize controller";
        for (;;);
    }

    Color bg = {16, 27, 46};
    Color fg = {232, 238, 247};
    Color dim = {157, 178, 207};
    Color sel = {43, 111, 214};

    const char *fontPath = "/app0/assets/fonts/Gontserrat-Regular.ttf";
    FT_Face fTitle, fRow, fSmall;
    if (!scene->InitFont(&fTitle, fontPath, 64) ||
        !scene->InitFont(&fRow, fontPath, 38) ||
        !scene->InitFont(&fSmall, fontPath, 32))
    {
        DEBUGLOG << "Failed to initialize fonts";
        for (;;);
    }

    scan(CLIP_ROOT, 0);
    std::sort(g_clips.begin(), g_clips.end(), newer_first);

    int selIdx = 0, top = 0, frameID = 0;
    bool prevUp = false, prevDown = false;
    int holdUp = 0, holdDown = 0;
    int dirty = 2;
    char line[256];

    for (;;)
    {
        bool up = controller->DpadUpPressed();
        bool down = controller->DpadDownPressed();
        int move = 0;
        if (up)
        {
            if (!prevUp || (++holdUp > 20 && holdUp % 4 == 0)) move = -1;
        }
        else holdUp = 0;
        if (down)
        {
            if (!prevDown || (++holdDown > 20 && holdDown % 4 == 0)) move = 1;
        }
        else holdDown = 0;
        prevUp = up;
        prevDown = down;

        int count = (int)g_clips.size();
        if (count > 0 && move != 0)
        {
            selIdx += move;
            if (selIdx < 0) selIdx = 0;
            if (selIdx > count - 1) selIdx = count - 1;
            if (selIdx < top) top = selIdx;
            if (selIdx > top + VISIBLE_ROWS - 1) top = selIdx - VISIBLE_ROWS + 1;
            dirty = 2;
        }

        if (dirty > 0)
        {
            scene->FrameBufferFill(bg);
            scene->DrawText((char *)"PS4 Clip Manager", fTitle, 100, 60, bg, fg);

            if (g_scanErr)
                snprintf(line, sizeof(line), "Cannot open %s (error %d)", CLIP_ROOT, g_scanErr);
            else
                snprintf(line, sizeof(line), "Clips found: %d", count);
            scene->DrawText(line, fSmall, 100, 160, bg, dim);

            for (int i = 0; i < VISIBLE_ROWS; i++)
            {
                int idx = top + i;
                if (idx >= count) break;
                int y = LIST_TOP + i * ROW_H;
                Color rowBg = bg;
                if (idx == selIdx)
                {
                    scene->DrawRectangle(80, y - 6, FRAME_WIDTH - 160, ROW_H - 4, sel);
                    rowBg = sel;
                }
                snprintf(line, sizeof(line), "%s    %s    %lld MB",
                         g_clips[idx].game.c_str(), g_clips[idx].name.c_str(),
                         g_clips[idx].size / 1048576);
                scene->DrawText(line, fRow, 100, y, rowBg, fg);
            }

            scene->DrawText((char *)"Up / Down: select clip", fSmall, 100, 940, bg, dim);
            snprintf(line, sizeof(line), "jailbreak codes: get=%d jail=%d set=%d", g_jbGet, g_jbJail, g_jbSet);
            scene->DrawText(line, fSmall, 100, 990, bg, dim);
            dirty--;
        }

        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }
    return 0;
}
