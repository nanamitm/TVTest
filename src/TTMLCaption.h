/*
  TVTest
  Copyright(c) 2008-2020 DBCTRADO

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/


#ifndef TVTEST_TTML_CAPTION_H
#define TVTEST_TTML_CAPTION_H


#include <cstdint>
#include <string>


namespace TVTest
{

	namespace TTMLCaption
	{

		/*
			ARIB-TTML の字幕文書から字幕パネルに表示する文字を取り出す

			段落(p)ごとに、改行(br)で区切った行を "\r\n" で終わる形で並べる。
			fExcludeRuby が true の場合、振り仮名(arib-tt:ruby が "text" の範囲と、
			文書中で最も大きい文字の6割以下の大きさの文字だけからなる段落)を除く。
			外字(私用領域の文字)は "〓" にする。
			文書として解析できない場合は false を返す。
		*/
		bool ExtractText(const uint8_t *pData, size_t DataSize, bool fExcludeRuby, std::wstring *pText);

	} // namespace TTMLCaption

} // namespace TVTest


#endif
