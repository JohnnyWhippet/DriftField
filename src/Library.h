#pragma once
#include "Layer.h"

// The wavetable library: imported copies kept in one folder, sub-folders shown as groups in the wave menu.
namespace df::library
{
inline juce::File& root()    // under %TMP%; change it here
{
    static juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DriftfieldLibrary");
    return folder;
}

inline bool contains (const juce::File& f) { return f.isAChildOf (root()); }

inline juce::Array<juce::File> tables()
{
    auto found = root().findChildFiles (juce::File::findFiles, true, "*.wav");    // empty if there is no folder yet
    found.sort();
    return found;
}

struct Imported
{
    juce::Array<juce::File> files;    // the library copies
    juce::StringArray refused;        // "name: why"
};

// takes files and folders; a file found in a folder is grouped under its parent folder's name
inline Imported import (const juce::Array<juce::File>& sources)
{
    Imported result;
    auto add = [&result] (const juce::File& source, const juce::String& group)
    {
        juce::String problem;
        if (openWavetable (source, problem) == nullptr) { result.refused.add (problem); return; }

        const auto folder = group.isEmpty() ? root() : root().getChildFile (group);
        if (folder.createDirectory().failed()) { result.refused.add (source.getFileName() + ": can't create " + folder.getFullPathName()); return; }

        auto copy = folder.getChildFile (source.getFileName());
        if (copy.existsAsFile() && ! copy.hasIdenticalContentTo (source))    // same name, different table: keep both
            copy = folder.getNonexistentChildFile (source.getFileNameWithoutExtension(), source.getFileExtension());
        if (! copy.existsAsFile() && ! source.copyFileTo (copy)) { result.refused.add (source.getFileName() + ": copy failed"); return; }
        result.files.add (copy);
    };

    for (const auto& source : sources)
    {
        if (source.isDirectory())
            for (const auto& f : source.findChildFiles (juce::File::findFiles, true, "*.wav")) add (f, f.getParentDirectory().getFileName());
        else
            add (source, {});
    }
    return result;
}

// to the recycle bin; takes one table or a whole group, and nothing outside the library
inline bool remove (const juce::File& target)
{
    return contains (target) && target.exists() && target.moveToTrash();
}
}
