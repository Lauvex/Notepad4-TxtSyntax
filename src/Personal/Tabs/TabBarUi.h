#pragma once

#include <windows.h>
#include <cstddef>

class TabWorkspace;

struct TabBarUiHost {
	TabWorkspace *workspace;
	const WCHAR *activePath;
	bool (*isModified)();
	bool (*switchTo)(std::size_t);
	bool (*closeAt)(std::size_t);
	bool (*canReopenClosed)();
	bool (*reopenClosed)();
};

void TabBarUi_Attach(HWND tabBar, HWND tooltip, const TabBarUiHost &host) noexcept;
void TabBarUi_Detach(HWND tabBar, HWND tooltip) noexcept;
void TabBarUi_DrawItem(const DRAWITEMSTRUCT *item) noexcept;
