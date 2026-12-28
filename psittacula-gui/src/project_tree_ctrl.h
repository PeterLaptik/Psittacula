#ifndef GUI_PROJECT_TREE_CTRL_INCLUDED_H
#define GUI_PROJECT_TREE_CTRL_INCLUDED_H

#include <wx/treectrl.h>
#include <wx/string.h>

#include <vector>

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

            /// Re-reads the tree contents from disk at the current root
            /// (discard-and-rebuild; expansion states are not preserved,
            /// check-mark badges are re-applied from the current set).
            /// Used by the Project tab root's "Rescan" popup entry.
            void Rescan();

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

            /// Marks the given items with an extra green check-mark image
            /// (overlaid on the normal file/folder icon). Used by MainFrame
            /// to badge the model connection file of the active dialogue
            /// tab; pass an empty list to clear all marks.
            void SetMarkedPaths(const std::vector<wxString> &paths);

        private:
            class ItemData;

            void PopulateRoot();
            void PopulateChildren(const wxTreeItemId &parent_item, const wxString &parent_path);

            // Applies the current overlay (or plain) image index to a item
            void ApplyImage(const wxTreeItemId &item);

            void OnItemExpanding(wxTreeEvent &event);

            // Separator/case-insensitive comparison key for a path: tree item
            // paths and mark paths come from different producers (the tree
            // string-concatenates its root, WorkingDir::GetModelsList()
            // returns iterator forms) so they can disagree on '/' vs '\\'
            // ("...Psittacula/models\gpt.txt" vs "...Psittacula\models\GPT.txt").
            // lexically_normal() also folds '/' to the platform separator on
            // Windows; that canonical form is the comparison key.
            static std::wstring MakePathKey(const wxString &path);

            wxString m_root_path;

            // Paths currently badged with the check-mark overlay
            std::vector<wxString> m_marked_paths;

            // MakePathKey() of every entry in m_marked_paths (kept in lockstep
            // by SetMarkedPaths()), so per-item matching needs no re-normalization
            std::vector<std::wstring> m_marked_keys;

            wxDECLARE_EVENT_TABLE();
    };

} // namespace gui

#endif // GUI_PROJECT_TREE_CTRL_INCLUDED_H
