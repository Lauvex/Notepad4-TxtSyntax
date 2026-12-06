#include "TabEditorHost.h"
#include <cstdlib>
#include "config.h"
#include "SciCall.h"

void TabEditorHost::RetainCurrentDocument() noexcept {
	const HANDLE current = SciCall_GetDocPointer();
	if (document == current) return;
	ReleaseDocument();
	document = current;
	SciCall_AddRefDocument(document);
}

void TabEditorHost::ReleaseDocument() noexcept {
	if (document) {
		SciCall_ReleaseDocument(document);
		document = nullptr;
	}
}

void TabEditorHost::AttachDocument() const noexcept {
	SciCall_SetDocPointer(document);
}

void TabEditorHost::CaptureView() noexcept {
	anchor = SciCall_GetAnchor();
	caret = SciCall_GetCurrentPos();
	topLine = SciCall_GetFirstVisibleLine();
	xOffset = SciCall_GetXOffset();
}

void TabEditorHost::RestoreView() const noexcept {
	SciCall_SetSel(anchor, caret);
	SciCall_SetFirstVisibleLine(topLine);
	SciCall_SetXOffset(xOffset);
}
