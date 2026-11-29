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
