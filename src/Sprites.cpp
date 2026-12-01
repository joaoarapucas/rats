#include "Sprites.h"

bool AnimatedSprite::Load(const std::string& path, std::string& error)
{
    frames.clear();
    timing = GifImage{};

    GifImage image;
    if (!LoadGif(path, image, error)) return false;

    std::vector<Texture> uploaded;
    uploaded.reserve(image.frames.size());
    for (GifFrame& frame : image.frames) {
        Texture texture;
        if (!texture.Create(image.width, image.height, frame.rgba.data())) {
            error = path + ": falha ao criar textura";
            return false;
        }
        uploaded.push_back(std::move(texture));
        frame.rgba.clear();
        frame.rgba.shrink_to_fit();
    }
    frames = std::move(uploaded);
    timing = std::move(image);
    return true;
}

const Texture* AnimatedSprite::FrameAt(double seconds) const
{
    if (frames.empty()) return nullptr;
    return &frames[static_cast<std::size_t>(timing.FrameAt(seconds))];
}

void GameSprites::Load(const std::string& assetDir, std::vector<std::string>& errors)
{
    std::string error;
    for (int i = 0; i < MAX_RATS; ++i) {
        if (!rats[i].Load(assetDir + "/rats/" + RatSpriteName(i) + ".gif", error)) errors.push_back(error);
    }
    if (!cheese.Load(assetDir + "/CHEESE.gif", error)) errors.push_back(error);
}
