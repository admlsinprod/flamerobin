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

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifndef WX_PRECOMP
    #include "wx/wx.h"
#endif

#include <wx/dirdlg.h>
#include <wx/textdlg.h>
#include <wx/utils.h>

#include "gui/SqlQueryTabs.h"

namespace
{
enum
{
    ID_tab_new = wxID_HIGHEST + 1,
    ID_tab_rename,
    ID_tab_close,
    ID_tab_import,
    ID_tab_open_folder
};

const int saveDelayMs = 1500;
}

SqlQueryTabs::SqlQueryTabs(wxWindow* parent, wxStyledTextCtrl* editor,
        DocumentHandler onDocument)
    : wxPanel(parent, wxID_ANY), editorM(editor), onDocumentM(onDocument),
        activeM(-1), dirtyM(false), ignoreEventsM(false),
        saveErrorShownM(false), saveTimerM(this)
{
    notebookM = new wxNotebook(this, wxID_ANY, wxDefaultPosition,
        wxDefaultSize, wxNB_TOP | wxNB_NOPAGETHEME);
    buttonAddM = new wxButton(this, wxID_ANY, "+", wxDefaultPosition,
        wxDefaultSize, wxBU_EXACTFIT);
    buttonAddM->SetToolTip(_("New tab"));

    wxBoxSizer* sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(notebookM, 1, wxEXPAND);
    sizer->Add(buttonAddM, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 2);
    SetSizer(sizer);

    notebookM->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, &SqlQueryTabs::OnPageChanged,
        this);
    notebookM->Bind(wxEVT_CONTEXT_MENU, &SqlQueryTabs::OnContextMenu, this);
    notebookM->Bind(wxEVT_LEFT_DCLICK, &SqlQueryTabs::OnDoubleClick, this);
    buttonAddM->Bind(wxEVT_BUTTON, &SqlQueryTabs::OnAddClick, this);
    Bind(wxEVT_TIMER, &SqlQueryTabs::OnSaveTimer, this);

    Hide();
}

SqlQueryTabs::~SqlQueryTabs()
{
    // close() must have been called while the editor still existed; here
    // the editor may already be gone, so it is not touched
    saveTimerM.Stop();
}

wxString SqlQueryTabs::getLockName(const wxString& directory)
{
    // FNV-1a of the directory: the name of a Windows mutex can't have
    // backslashes, and the same database may be registered in several
    // user homes
    wxString lower(directory.Lower());
    unsigned long long hash = 14695981039346656037ULL;
    for (wxString::const_iterator it = lower.begin(); it != lower.end(); ++it)
    {
        hash ^= (unsigned long long)(*it).GetValue();
        hash *= 1099511628211ULL;
    }
    return wxString::Format("FlameRobin-SavedQueries-%s-%llx",
        wxGetUserId().c_str(), hash);
}

bool SqlQueryTabs::open(const wxString& directory, wxString& error)
{
    if (isOpen())
        close();

    std::unique_ptr<wxSingleInstanceChecker> lock(new wxSingleInstanceChecker);
    if (!lock->Create(getLockName(directory)) || lock->IsAnotherRunning())
    {
        error = _("The saved queries of this database are already open in another SQL editor window.");
        return false;
    }

    std::unique_ptr<SavedQueryStore> store(new SavedQueryStore(directory));
    int active = 0;
    std::vector<SavedQuery> queries(store->load(active));
    bool firstUse = queries.empty();
    if (firstUse)
    {
        SavedQuery query;
        query.name = wxString::Format("%s 1", _("Query").c_str());
        query.text = editorM->GetText();
        queries.push_back(query);
        active = 0;
    }

    storeM = std::move(store);
    lockM = std::move(lock);
    saveErrorShownM = false;

    ignoreEventsM = true;
    for (const SavedQuery& query : queries)
    {
        Tab tab;
        tab.name = query.name;
        tab.document = createDocument(query.text);
        tabsM.push_back(tab);
        appendPage(query.name);
    }
    ignoreEventsM = false;

    activeM = -1;
    activate(active);
    if (firstUse)
    {
        dirtyM = true;
        saveActive();
    }

    Show();
    updateHeight();
    if (GetParent())
        GetParent()->Layout();
    return true;
}

void SqlQueryTabs::close()
{
    if (!isOpen())
        return;

    saveTimerM.Stop();
    saveActive();
    saveIndex();

    ignoreEventsM = true;
    // the editor keeps a document of its own, the tab documents are released
    void* blank = editorM->CreateDocument();
    editorM->SetDocPointer(blank);
    editorM->ReleaseDocument(blank);
    editorM->SetCodePage(wxSTC_CP_UTF8);
    onDocumentM(true);
    for (const Tab& tab : tabsM)
        editorM->ReleaseDocument(tab.document);
    tabsM.clear();
    activeM = -1;
    dirtyM = false;
    notebookM->DeleteAllPages();
    ignoreEventsM = false;

    storeM.reset();
    lockM.reset();

    Hide();
    if (GetParent())
        GetParent()->Layout();
}

void* SqlQueryTabs::createDocument(const wxString& text)
{
    void* document = editorM->CreateDocument();
    // keep the document being shown alive while the editor is borrowed
    void* previous = editorM->GetDocPointer();
    editorM->AddRefDocument(previous);

    bool ignoring = ignoreEventsM;
    ignoreEventsM = true;
    editorM->SetDocPointer(document);
    // Scintilla keeps the code page, lexer and keywords in the document
    editorM->SetCodePage(wxSTC_CP_UTF8);
    onDocumentM(true);
    editorM->SetText(text);
    editorM->EmptyUndoBuffer();
    editorM->SetSavePoint();
    editorM->GotoPos(0);
    editorM->SetDocPointer(previous);
    editorM->ReleaseDocument(previous);
    ignoreEventsM = ignoring;
    return document;
}

void SqlQueryTabs::activate(int index)
{
    if (index < 0 || index >= int(tabsM.size()) || index == activeM)
        return;
    bool changed = activeM >= 0;
    // stays on the tab whose text could not be written, it would be lost
    // when the tabs are closed
    if (changed)
        saveErrorShownM = false;    // asked by the user: warn again
    if (changed && !saveActive())
    {
        notebookM->ChangeSelection(activeM);
        return;
    }

    bool ignoring = ignoreEventsM;
    ignoreEventsM = true;
    editorM->SetDocPointer(tabsM[index].document);
    activeM = index;
    dirtyM = false;
    if (notebookM->GetSelection() != index)
        notebookM->ChangeSelection(index);
    ignoreEventsM = ignoring;

    onDocumentM(false);
    saveIndex();
    if (changed && onTabChangedM)
        onTabChangedM();
}

void SqlQueryTabs::appendPage(const wxString& name)
{
    // the pages are empty: the notebook is only the tab strip
    wxPanel* page = new wxPanel(notebookM, wxID_ANY);
    page->SetMinSize(wxSize(1, 1));
    notebookM->AddPage(page, name, false);
}

void SqlQueryTabs::updateHeight()
{
    int height = notebookM->CalcSizeFromPage(wxSize(1, 1)).GetHeight();
    int minimum = GetCharHeight() + 10;
    if (height < minimum)
        height = minimum;
    notebookM->SetMinSize(wxSize(-1, height));
    Layout();
}

std::vector<wxString> SqlQueryTabs::getNames() const
{
    std::vector<wxString> names;
    for (const Tab& tab : tabsM)
        names.push_back(tab.name);
    return names;
}

void SqlQueryTabs::saveIndex()
{
    if (isOpen())
        storeM->saveIndex(getNames(), activeM);
}

bool SqlQueryTabs::saveActive()
{
    saveTimerM.Stop();
    if (!isOpen() || activeM < 0 || !dirtyM)
        return true;

    if (!storeM->saveText(tabsM[activeM].name, editorM->GetText()))
    {
        // only once: the save timer would repeat the message on every change
        if (!saveErrorShownM)
        {
            saveErrorShownM = true;
            wxMessageBox(wxString::Format(
                _("The query \"%s\" could not be saved in\n\n%s\n\nCopy its text to a safe place."),
                tabsM[activeM].name.c_str(), storeM->getDirectory().c_str()),
                _("Saved queries"), wxOK | wxICON_ERROR, this);
        }
        return false;
    }
    saveErrorShownM = false;
    dirtyM = false;
    return true;
}

void SqlQueryTabs::editorChanged()
{
    if (!isOpen() || ignoreEventsM || activeM < 0)
        return;
    dirtyM = true;
    saveTimerM.StartOnce(saveDelayMs);
}

wxString SqlQueryTabs::getActiveName() const
{
    if (activeM < 0 || activeM >= int(tabsM.size()))
        return wxEmptyString;
    return tabsM[activeM].name;
}

wxString SqlQueryTabs::getDirectory() const
{
    return isOpen() ? storeM->getDirectory() : wxString();
}

void SqlQueryTabs::addTab(const wxString& name, const wxString& text)
{
    if (!isOpen())
        return;

    Tab tab;
    tab.name = SavedQueryStore::uniqueName(getNames(),
        SavedQueryStore::sanitizeName(name));
    tab.document = createDocument(text);
    tabsM.push_back(tab);
    appendPage(tab.name);
    storeM->saveText(tab.name, text);
    activate(int(tabsM.size()) - 1);
}

void SqlQueryTabs::newTab()
{
    std::vector<wxString> names(getNames());
    wxString name;
    for (int n = 1; ; ++n)
    {
        name = wxString::Format("%s %d", _("Query").c_str(), n);
        if (SavedQueryStore::uniqueName(names, name) == name)
            break;
    }
    addTab(name, wxEmptyString);
}

void SqlQueryTabs::renameTab(int index)
{
    if (index < 0 || index >= int(tabsM.size()))
        return;

    wxString oldName(tabsM[index].name);
    wxString newName = SavedQueryStore::sanitizeName(wxGetTextFromUser(
        _("New name of the tab:"), _("Rename Tab"), oldName, this));
    if (newName.empty() || newName == oldName)
        return;

    for (size_t i = 0; i < tabsM.size(); ++i)
    {
        if (int(i) != index && tabsM[i].name.CmpNoCase(newName) == 0)
        {
            wxMessageBox(wxString::Format(
                _("There is already a tab named \"%s\"."), newName.c_str()),
                _("Rename Tab"), wxOK | wxICON_WARNING, this);
            return;
        }
    }

    if (index == activeM)
        saveActive();
    if (!storeM->rename(oldName, newName))
    {
        wxMessageBox(wxString::Format(
            _("The file of the tab \"%s\" could not be renamed."),
            oldName.c_str()), _("Rename Tab"), wxOK | wxICON_ERROR, this);
        return;
    }
    tabsM[index].name = newName;
    notebookM->SetPageText(index, newName);
    saveIndex();
    if (index == activeM)
        onDocumentM(false);
}

void SqlQueryTabs::closeTab(int index)
{
    if (index < 0 || index >= int(tabsM.size()))
        return;

    wxString name(tabsM[index].name);
    int res = wxMessageBox(wxString::Format(
        _("Close the tab \"%s\"?\n\nIts text is moved to the folder\n%s\nand can be recovered from there."),
        name.c_str(), (storeM->getDirectory() + SavedQueryStore::closedDirName).c_str()),
        _("Close Tab"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this);
    if (res != wxYES)
        return;

    // there is always one tab
    if (tabsM.size() == 1)
        newTab();
    if (index == activeM)
        activate(index + 1 < int(tabsM.size()) ? index + 1 : index - 1);
    if (index == activeM)
        return;    // its text could not be saved

    storeM->remove(name);
    void* document = tabsM[index].document;

    ignoreEventsM = true;
    notebookM->DeletePage(index);
    tabsM.erase(tabsM.begin() + index);
    if (activeM > index)
        --activeM;
    if (notebookM->GetSelection() != activeM)
        notebookM->ChangeSelection(activeM);
    ignoreEventsM = false;

    editorM->ReleaseDocument(document);
    saveIndex();
}

void SqlQueryTabs::importTabs()
{
    wxDirDialog dlg(this, _("Folder with the .sql files to import as tabs"),
        wxEmptyString, wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK)
        return;

    std::vector<wxString> names(getNames());
    std::vector<SavedQuery> queries(
        SavedQueryStore::readFolder(dlg.GetPath(), names));
    if (queries.empty())
    {
        wxMessageBox(_("No .sql file was found in this folder."),
            _("Import Tabs"), wxOK | wxICON_INFORMATION, this);
        return;
    }

    for (const SavedQuery& query : queries)
    {
        Tab tab;
        tab.name = query.name;
        tab.document = createDocument(query.text);
        tabsM.push_back(tab);
        appendPage(query.name);
        storeM->saveText(query.name, query.text);
    }
    saveIndex();
    wxMessageBox(wxString::Format(_("%d tab(s) imported."),
        int(queries.size())), _("Import Tabs"), wxOK | wxICON_INFORMATION,
        this);
}

int SqlQueryTabs::tabFromScreenPoint(const wxPoint& point) const
{
    long flags = 0;
    return notebookM->HitTest(notebookM->ScreenToClient(point), &flags);
}

void SqlQueryTabs::OnPageChanged(wxBookCtrlEvent& event)
{
    event.Skip();
    if (ignoreEventsM)
        return;
    int selection = event.GetSelection();
    if (selection != activeM)
        activate(selection);
    editorM->SetFocus();
}

void SqlQueryTabs::OnContextMenu(wxContextMenuEvent& event)
{
    wxPoint position(event.GetPosition());
    int index = activeM;
    if (position != wxDefaultPosition)
    {
        int hit = tabFromScreenPoint(position);
        if (hit != wxNOT_FOUND)
            index = hit;
    }
    activate(index);

    wxMenu menu;
    menu.Append(ID_tab_new, _("&New tab"));
    menu.Append(ID_tab_rename, _("&Rename tab..."));
    menu.Append(ID_tab_close, _("&Close tab..."));
    menu.AppendSeparator();
    menu.Append(ID_tab_import, _("&Import tabs from folder..."));
    menu.Append(ID_tab_open_folder, _("&Open folder of the saved queries"));

    wxPoint menuPosition(position == wxDefaultPosition ? wxDefaultPosition
        : notebookM->ScreenToClient(position));
    switch (notebookM->GetPopupMenuSelectionFromUser(menu, menuPosition))
    {
        case ID_tab_new:
            newTab();
            break;
        case ID_tab_rename:
            renameTab(index);
            break;
        case ID_tab_close:
            closeTab(index);
            break;
        case ID_tab_import:
            importTabs();
            break;
        case ID_tab_open_folder:
            if (isOpen())
                wxLaunchDefaultApplication(storeM->getDirectory());
            break;
        default:
            break;
    }
}

void SqlQueryTabs::OnDoubleClick(wxMouseEvent& event)
{
    long flags = 0;
    int index = notebookM->HitTest(event.GetPosition(), &flags);
    if (index == wxNOT_FOUND)
    {
        event.Skip();
        return;
    }
    renameTab(index);
}

void SqlQueryTabs::OnAddClick(wxCommandEvent& WXUNUSED(event))
{
    newTab();
    editorM->SetFocus();
}

void SqlQueryTabs::OnSaveTimer(wxTimerEvent& WXUNUSED(event))
{
    saveActive();
}
