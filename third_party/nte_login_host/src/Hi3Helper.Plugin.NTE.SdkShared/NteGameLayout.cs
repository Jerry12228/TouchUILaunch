using System;
using System.IO;

namespace Nte.Login;

// The regional SDK belongs to GameRoot; the selected content may live under HD.
// Keep that exact executable rather than substituting another installed edition.
internal sealed record NteGameLayout(string ContentRoot, string GameExecutable, string Edition)
{
    internal string ClientDirectory => Path.Combine(ContentRoot, "Client");

    internal static NteGameLayout ForExecutable(string gameRoot, string gameExecutable)
    {
        string root = Path.GetFullPath(gameRoot), selected = Path.GetFullPath(gameExecutable);
        foreach (string edition in new[] { "", "hd", "uhd" })
        {
            string content = Path.Combine(root, edition);
            string executable = Path.Combine(content, NteRegionDefinition.GameExecutableRelativePath);
            if (executable.Equals(selected, StringComparison.OrdinalIgnoreCase)) return new(content, executable, edition);
        }

        throw new ArgumentException("Selected NTE client is outside the installed Client layout.");
    }

    internal static NteGameLayout Resolve(string gameRoot, string? selectedExecutable = null)
    {
        string root = Path.GetFullPath(gameRoot);
        if (selectedExecutable != null)
        {
            var layout = ForExecutable(root, selectedExecutable);
            if (!File.Exists(layout.GameExecutable)) throw new FileNotFoundException("Selected NTE client is missing.", layout.GameExecutable);
            return layout;
        }
        NteGameLayout? found = null;
        foreach (string edition in new[] { "", "hd", "uhd" })
        {
            string content = Path.Combine(root, edition);
            string executable = Path.Combine(content, NteRegionDefinition.GameExecutableRelativePath);
            if (!File.Exists(executable)) continue;
            if (found != null) throw new AmbiguousClientException();
            found = new(content, executable, edition);
        }

        return found ?? throw new FileNotFoundException("Installed NTE client is missing.");
    }

    internal sealed class AmbiguousClientException()
        : ArgumentException("Multiple NTE clients installed. Specify --game-executable.") { }
}
