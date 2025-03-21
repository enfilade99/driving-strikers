/*
 * Copyright (C) 2025 Reality Jump and LD2K
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#ifndef CD_SHIFT
#define CD_SHIFT 0
#endif

#if IS_DEMO_MODE || IS_NETDEMO_MODE
#define CD_TITLE (2 + CD_SHIFT)
#define CD_CASTLE (3 + CD_SHIFT)
#define CD_BEACH (3 + CD_SHIFT)
#define CD_LAVA (3 + CD_SHIFT)
#define CD_URBAN (3 + CD_SHIFT)
#define CD_CONNECT (4 + CD_SHIFT)
#define CD_THEME (5 + CD_SHIFT)
#define CD_HOLIDAY (3 + CD_SHIFT)
#else
#define CD_TITLE (2 + CD_SHIFT)
#define CD_CASTLE (3 + CD_SHIFT)
#define CD_BEACH (4 + CD_SHIFT)
#define CD_LAVA (5 + CD_SHIFT)
#define CD_URBAN (6 + CD_SHIFT)
#define CD_CONNECT (7 + CD_SHIFT)
#define CD_THEME (8 + CD_SHIFT)
#define CD_HOLIDAY (9 + CD_SHIFT)
#endif
