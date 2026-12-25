using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace percentCool.Utilities
{
    internal class CodeParser
    {
        public static string[] ParseLineIntoTokens(string inp, Request requ)
        {
            List<string> tokens = new List<string>();

            bool isReadingString = false;
            string temp = "";

            for (int c = 0; c < inp.Length; c++)
            {
                char currentChar = inp[c];
                char previousChar = c > 0 ? inp[c - 1] : '\0';
                char nextChar = c + 1 < inp.Length ? inp[c + 1] : '\0';
                if(previousChar != '\\' && currentChar == '"')
                {
                    if(isReadingString) {
                        temp = temp.Replace("\\n", "\n");
                        tokens.Add(temp);
                        temp = "";
                        isReadingString = false;
                    }
                    else
                    {
                        if(temp != string.Empty) tokens.Add(temp);
                        temp = "";
                        isReadingString = true;
                    }
                }
                else
                {
                    if (!isReadingString && currentChar == ' ')
                    {
                        if (temp != string.Empty) tokens.Add(temp);
                        temp = "";
                    }
                    else
                    {
                        temp += (currentChar == '\\' && nextChar == '"') ? "" : currentChar;
                    }
                }
            }

            if(isReadingString)
            {
                Program.Error("Unterminated string", requ);
                return new string[0];
            }

            if(temp != string.Empty) tokens.Add(temp);

            return tokens.ToArray();
        }
    }
}
