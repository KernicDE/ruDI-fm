#pragma once

#include <QtCore/Qt>

namespace ChannelRoles {
enum Role {
    Name = Qt::UserRole,
    Description,
    Title,
    CoverUrl,
    Favorite,
    Playing,
    Header,
    Group,
    ChannelIndex,
    TitleState = 272,
    TitleLoading = 0,
    TitleLoaded = 1,
    TitleUnavailable = 2,
};
}

namespace ShowRoles {
enum Role {
    Name = Qt::UserRole + 9,
    Time,
    Channel,
    Live,
    Header,
    ShowIndex,
    ChannelIndex,
};
}
