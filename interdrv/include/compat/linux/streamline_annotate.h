/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The vendor 5.10 kernel carried ARM's Streamline (gator) annotation
 * header; mainline has no such thing. The annotations are profiler marks
 * only, so they compile to nothing here.
 */
#ifndef STREAMLINE_ANNOTATE_H
#define STREAMLINE_ANNOTATE_H

#define ANNOTATE_RED    0x0000ff1b
#define ANNOTATE_BLUE   0xff00001b
#define ANNOTATE_GREEN  0x00ff001b
#define ANNOTATE_PURPLE 0xff00ff1b
#define ANNOTATE_YELLOW 0x00ffff1b
#define ANNOTATE_CYAN   0xffff001b
#define ANNOTATE_WHITE  0xffffff1b
#define ANNOTATE_LTGRAY 0xbbbbbb1b
#define ANNOTATE_DKGRAY 0x5555551b
#define ANNOTATE_BLACK  0x0000001b

#define ANNOTATE(str) do { } while (0)
#define ANNOTATE_CHANNEL(channel, str) do { } while (0)
#define ANNOTATE_COLOR(color, str) do { } while (0)
#define ANNOTATE_CHANNEL_COLOR(channel, color, str) do { } while (0)
#define ANNOTATE_END() do { } while (0)
#define ANNOTATE_CHANNEL_END(channel) do { } while (0)
#define ANNOTATE_NAME_CHANNEL(channel, group, str) do { } while (0)
#define ANNOTATE_NAME_GROUP(group, str) do { } while (0)
#define ANNOTATE_VISUAL(data, length, str) do { } while (0)
#define ANNOTATE_MARKER() do { } while (0)
#define ANNOTATE_MARKER_STR(str) do { } while (0)
#define ANNOTATE_MARKER_COLOR(color) do { } while (0)
#define ANNOTATE_MARKER_COLOR_STR(color, str) do { } while (0)

#endif /* STREAMLINE_ANNOTATE_H */
