#pragma once

#include <windows.h>
#include "Scintilla.h"

struct TabEditorHost {
	HANDLE document{};
	Sci_Position anchor{};
	Sci_Position caret{};
	Sci_Line topLine{};
	int xOffset{};

	void RetainCurrentDocument() noexcept;
	void ReleaseDocument() noexcept;
	void AttachDocument() const noexcept;
	void CaptureView() noexcept;
	void RestoreView() const noexcept;
};
