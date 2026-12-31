/*
  Copyright (c) 2004-2026 The FlameRobin Development Team

  Permission is hereby granted, free of charge, to any person obtaining
  a copy of this software and associated documentation files (the
  "Software"), to deal in the Software without restriction, including
  without limitation the rights to use, copy, modify, merge, publish,
  distribute, sublicense, and/or sell copies of the Software, and to
  permit persons to whom the Software is furnished to do so, subject to
  the following conditions:

  The above copyright notice and this permission notice shall be included
  in all copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
  EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
  MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
  IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
  CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
  TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
  SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#ifndef FR_SQLQUERYTABS_H
#define FR_SQLQUERYTABS_H

#include <wx/wx.h>
#include <wx/notebook.h>
#include <wx/snglinst.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

#include <functional>
#include <memory>
#include <vector>

#include "core/SavedQueryStore.h"

// Tab strip above the SQL editor with the saved queries of one database.
//
// There is a single editor control: every tab owns its own Scintilla
// document, and selecting a tab shows its document in the editor, so text,
// undo history and caret are kept per tab. The text of the active tab is
// saved to disk shortly after each change, when another tab is selected and
// when the tabs are closed (see SavedQueryStore for the file layout).
//
// The saved queries of a database are opened by one window at a time, also
// across FlameRobin instances, so two windows never overwrite each other's
// files.
class SqlQueryTabs: public wxPanel
{
public:
    // Called with the new document shown in the editor. "created" is true
    // the first time a document is shown, when the editor settings that
    // Scintilla keeps per document (lexer, keywords, tab width...) have to
    // be applied to it.
    typedef std::function<void(bool created)> DocumentHandler;

    SqlQueryTabs(wxWindow* parent, wxStyledTextCtrl* editor,
        DocumentHandler onDocument);
    virtual ~SqlQueryTabs();

    // Loads the saved queries in "directory" and shows them. Returns false
    // (with the reason in "error") if another window already has them open.
    bool open(const wxString& directory, wxString& error);
    // Saves the active tab and releases the documents; the editor is left
    // with a new empty document.
    void close();
    bool isOpen() const { return storeM != nullptr; }

    // called when another tab is shown, not when the tabs are opened
    void setTabChangedHandler(std::function<void()> handler)
    {
        onTabChangedM = handler;
    }

    void addTab(const wxString& name, const wxString& text);
    // to be called on every change of the editor text
    void editorChanged();
    bool saveActive();
    wxString getActiveName() const;
    wxString getDirectory() const;
private:
    struct Tab
    {
        wxString name;
        void* document;
    };

    wxStyledTextCtrl* editorM;
    DocumentHandler onDocumentM;
    std::function<void()> onTabChangedM;
    wxNotebook* notebookM;
    wxButton* buttonAddM;
    std::unique_ptr<SavedQueryStore> storeM;
    std::unique_ptr<wxSingleInstanceChecker> lockM;
    std::vector<Tab> tabsM;
    int activeM;
    bool dirtyM;
    bool ignoreEventsM;
    bool saveErrorShownM;
    wxTimer saveTimerM;

    void* createDocument(const wxString& text);
    void activate(int index);
    void appendPage(const wxString& name);
    void removeTab(int index);
    void saveIndex();
    void updateHeight();
    std::vector<wxString> getNames() const;
    int tabFromScreenPoint(const wxPoint& point) const;
    static wxString getLockName(const wxString& directory);

    void newTab();
    void renameTab(int index);
    void closeTab(int index);
    void importTabs();

    void OnPageChanged(wxBookCtrlEvent& event);
    void OnContextMenu(wxContextMenuEvent& event);
    void OnDoubleClick(wxMouseEvent& event);
    void OnAddClick(wxCommandEvent& event);
    void OnSaveTimer(wxTimerEvent& event);
};

#endif // FR_SQLQUERYTABS_H
