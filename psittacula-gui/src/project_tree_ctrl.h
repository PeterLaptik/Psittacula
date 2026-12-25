#ifndef GUI_PROJECT_TREE_CTRL_INCLUDED_H
#define GUI_PROJECT_TREE_CTRL_INCLUDED_H

#include <wx/treectrl.h>
#include <wx/string.h>

namespace gui {

    /// A directory tree that is strictly rooted at a given project folder.
    ///
    /// Unlike wxGenericDirCtrl (which always exposes the whole filesystem -
    /// drives, parent directories, etc., with the project folder merely
    /// expanded/selected inside it), this control's root tree item *is* the
    /// project folder itself: there is no way to navigate "up" into outer /
    /// parent directories from here.
    ///
    /// Children are populated lazily: a directory gets a placeholder ("dummy")
    /// child so the expand arrow is shown, and the real contents are read from
    /// disk only when the node is actually expanded.
    class ProjectTreeCtrl : public wxTreeCtrl
    {
        public:
            ProjectTreeCtrl(wxWindow *parent, wxWindowID id, const wxString &root_path);

            /// Re-roots the tree at a new project directory, discarding the old tree.
            void SetRootPath(const wxString &root_path);

            /// Full absolute path of the currently selected item, or an empty
            /// string if nothing is usefully selected.
            wxString GetSelectedPath() const;

            /// Full absolute path of an arbitrary tree item (not necessarily
            /// the current selection, e.g. the item under a right-click that
            /// has not been explicitly selected yet); empty if the item is
            /// invalid or carries no path data (the lazy-population dummy
            /// placeholder child).
            wxString GetItemPath(const wxTreeItemId &item) const;

            /// True if the given tree item represents a directory.
            bool IsItemDir(const wxTreeItemId &item) const;

            /// Full absolute path of the project root folder.
            const wxString& GetRootPath() const { return m_root_path; }

        private:
            class ItemData;

            void PopulateRoot();
            void PopulateChildren(const wxTreeItemId &parent_item, const wxString &parent_path);

            void OnItemExpanding(wxTreeEvent &event);

            wxString m_root_path;

            wxDECLARE_EVENT_TABLE();
    };

} // namespace gui

#endif // GUI_PROJECT_TREE_CTRL_INCLUDED_H
