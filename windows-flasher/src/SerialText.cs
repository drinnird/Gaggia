namespace Gaggia.Flasher;
// Normalize LF-only and CRLF serial output even across read chunk boundaries.
internal sealed class SerialText
{
    private bool pendingCR;
    internal string Feed(string value)
    {
        var b=new System.Text.StringBuilder(value.Length+8);
        foreach(char c in value)
        {
            if(pendingCR){b.Append("\r\n");pendingCR=false;if(c=='\n')continue;}
            if(c=='\r')pendingCR=true;else if(c=='\n')b.Append("\r\n");else b.Append(c);
        }
        return b.ToString();
    }
    internal void Reset(){pendingCR=false;}
    internal string Flush(){if(!pendingCR)return "";pendingCR=false;return "\r\n";}
}
