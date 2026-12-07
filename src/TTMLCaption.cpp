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


#include "stdafx.h"
#include "TVTest.h"
#include "TTMLCaption.h"
#include <xmllite.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <map>
#include <vector>
#include <cwchar>
#include "Common/DebugDef.h"

#pragma comment(lib, "xmllite.lib")


namespace TVTest
{

namespace TTMLCaption
{

namespace
{


constexpr size_t MAX_DOCUMENT_SIZE = 1024 * 1024;
constexpr int MAX_DEPTH = 64;
// 文書中で最も大きい文字に対してこの割合以下の文字だけの段落を振り仮名とみなす
constexpr double RUBY_FONT_SIZE_RATIO = 0.6;

const wchar_t NAMESPACE_XML[] = L"http://www.w3.org/XML/1998/namespace";
const wchar_t NAMESPACE_TTML[] = L"http://www.w3.org/ns/ttml";
const wchar_t NAMESPACE_TTML_STYLING[] = L"http://www.w3.org/ns/ttml#styling";
const wchar_t NAMESPACE_ARIB_TT[] = L"http://www.arib.or.jp/ns/arib-tt";


// 文字の大きさとルビの指定
struct StyleProps
{
	double FontSize = 0.0;    // 0より大きければピクセル数
	double FontPercent = 0.0; // 0より大きければ親に対する割合(%)
	bool HasRuby = false;
	std::wstring Ruby;

	void Merge(const StyleProps &Src)
	{
		if (Src.FontSize > 0.0) {
			FontSize = Src.FontSize;
			FontPercent = 0.0;
		} else if (Src.FontPercent > 0.0) {
			FontSize = 0.0;
			FontPercent = Src.FontPercent;
		}
		if (Src.HasRuby) {
			HasRuby = true;
			Ruby = Src.Ruby;
		}
	}
};

struct ElementAttributes
{
	std::wstring ID;
	std::wstring StyleRefs;
	std::wstring Region;
	StyleProps Inline;
};

enum class ElementKind {
	Other,
	Head,
	Style,
	Region,
	Content, // body, div, p, span
	Paragraph,
	Break,
};

struct Context
{
	ElementKind Kind = ElementKind::Other;
	bool InHead = false;
	bool InBody = false;
	double FontSize = 0.0;
	std::wstring Ruby;
};

struct Run
{
	std::wstring Text;
	double FontSize = 0.0;
	bool Ruby = false;
	bool LineBreak = false;
};


bool IsXMLSpace(wchar_t c)
{
	return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
}


std::vector<std::wstring> SplitBySpace(const std::wstring &Str)
{
	std::vector<std::wstring> List;
	size_t i = 0;
	while (i < Str.length()) {
		while (i < Str.length() && IsXMLSpace(Str[i]))
			i++;
		const size_t Start = i;
		while (i < Str.length() && !IsXMLSpace(Str[i]))
			i++;
		if (i > Start)
			List.emplace_back(Str.substr(Start, i - Start));
	}
	return List;
}


// tts:fontSize は "幅 高さ" または "大きさ" で、高さを文字の大きさとして使う
void ParseFontSize(const std::wstring &Value, StyleProps *pProps)
{
	const std::vector<std::wstring> Tokens = SplitBySpace(Value);
	if (Tokens.empty())
		return;
	const std::wstring &Token = Tokens.back();
	wchar_t *pEnd;
	const double Size = std::wcstod(Token.c_str(), &pEnd);
	if (pEnd == Token.c_str() || !(Size > 0.0))
		return;
	if (std::wcscmp(pEnd, L"%") == 0) {
		pProps->FontPercent = Size;
		pProps->FontSize = 0.0;
	} else if (*pEnd == L'\0' || std::wcscmp(pEnd, L"px") == 0) {
		pProps->FontSize = Size;
		pProps->FontPercent = 0.0;
	}
}


bool IsNamespace(LPCWSTR pszURI, LPCWSTR pszNamespace)
{
	return pszURI != nullptr && std::wcscmp(pszURI, pszNamespace) == 0;
}


bool ReadAttributes(IXmlReader *pReader, ElementAttributes *pAttributes)
{
	HRESULT hr = pReader->MoveToFirstAttribute();
	while (hr == S_OK) {
		LPCWSTR pszName = nullptr, pszURI = nullptr, pszValue = nullptr;
		if (FAILED(pReader->GetLocalName(&pszName, nullptr))
				|| FAILED(pReader->GetNamespaceUri(&pszURI, nullptr))
				|| FAILED(pReader->GetValue(&pszValue, nullptr)))
			return false;

		if (IsNamespace(pszURI, NAMESPACE_XML)) {
			if (std::wcscmp(pszName, L"id") == 0)
				pAttributes->ID = pszValue;
		} else if (IsNamespace(pszURI, NAMESPACE_TTML_STYLING)) {
			if (std::wcscmp(pszName, L"fontSize") == 0)
				ParseFontSize(pszValue, &pAttributes->Inline);
		} else if (IsNamespace(pszURI, NAMESPACE_ARIB_TT)) {
			if (std::wcscmp(pszName, L"ruby") == 0) {
				pAttributes->Inline.HasRuby = true;
				pAttributes->Inline.Ruby = pszValue;
			}
		} else if (pszURI == nullptr || pszURI[0] == L'\0') {
			if (std::wcscmp(pszName, L"style") == 0)
				pAttributes->StyleRefs = pszValue;
			else if (std::wcscmp(pszName, L"region") == 0)
				pAttributes->Region = pszValue;
		}

		hr = pReader->MoveToNextAttribute();
	}

	return SUCCEEDED(hr) && SUCCEEDED(pReader->MoveToElement());
}


class CDocumentParser
{
public:
	bool Parse(const uint8_t *pData, size_t DataSize);
	std::wstring GetText(bool fExcludeRuby) const;

private:
	void OnStartElement(LPCWSTR pszName, LPCWSTR pszURI, const ElementAttributes &Attributes);
	void OnEndElement();
	void OnText(LPCWSTR pszText);
	StyleProps ResolveStyleRefs(const std::wstring &Refs) const;

	std::map<std::wstring, StyleProps> m_StyleMap;
	std::map<std::wstring, StyleProps> m_RegionMap;
	std::vector<Context> m_ContextStack;
	std::vector<std::vector<Run>> m_ParagraphList;
	bool m_fInParagraph = false;
};


bool CDocumentParser::Parse(const uint8_t *pData, size_t DataSize)
{
	if (pData == nullptr || DataSize == 0 || DataSize > MAX_DOCUMENT_SIZE)
		return false;

	Microsoft::WRL::ComPtr<IStream> Stream;
	Stream.Attach(::SHCreateMemStream(pData, static_cast<UINT>(DataSize)));
	if (!Stream)
		return false;

	Microsoft::WRL::ComPtr<IXmlReader> Reader;
	if (FAILED(::CreateXmlReader(__uuidof(IXmlReader), reinterpret_cast<void**>(Reader.GetAddressOf()), nullptr))
			|| FAILED(Reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit))
			|| FAILED(Reader->SetProperty(XmlReaderProperty_MaxElementDepth, MAX_DEPTH))
			|| FAILED(Reader->SetInput(Stream.Get())))
		return false;

	bool fRootFound = false;
	XmlNodeType NodeType;
	HRESULT hr;

	while ((hr = Reader->Read(&NodeType)) == S_OK) {
		switch (NodeType) {
		case XmlNodeType_Element:
			{
				LPCWSTR pszName = nullptr, pszURI = nullptr;
				if (FAILED(Reader->GetLocalName(&pszName, nullptr))
						|| FAILED(Reader->GetNamespaceUri(&pszURI, nullptr)))
					return false;
				if (m_ContextStack.empty()) {
					if (std::wcscmp(pszName, L"tt") != 0 || !IsNamespace(pszURI, NAMESPACE_TTML))
						return false;
					fRootFound = true;
				}
				const std::wstring Name(pszName), URI(pszURI != nullptr ? pszURI : L"");
				const bool fEmpty = Reader->IsEmptyElement() != FALSE;
				ElementAttributes Attributes;
				if (!ReadAttributes(Reader.Get(), &Attributes))
					return false;
				OnStartElement(Name.c_str(), URI.c_str(), Attributes);
				if (fEmpty)
					OnEndElement();
			}
			break;

		case XmlNodeType_EndElement:
			OnEndElement();
			break;

		case XmlNodeType_Text:
		case XmlNodeType_CDATA:
		case XmlNodeType_Whitespace:
			{
				LPCWSTR pszText = nullptr;
				if (FAILED(Reader->GetValue(&pszText, nullptr)))
					return false;
				OnText(pszText);
			}
			break;

		default:
			break;
		}
	}

	return SUCCEEDED(hr) && fRootFound;
}


void CDocumentParser::OnStartElement(LPCWSTR pszName, LPCWSTR pszURI, const ElementAttributes &Attributes)
{
	Context Parent;
	if (!m_ContextStack.empty())
		Parent = m_ContextStack.back();

	Context Ctx;
	Ctx.InHead = Parent.InHead;
	Ctx.InBody = Parent.InBody;
	Ctx.FontSize = Parent.FontSize;
	Ctx.Ruby = Parent.Ruby;

	if (!IsNamespace(pszURI, NAMESPACE_TTML)) {
		m_ContextStack.push_back(Ctx);
		return;
	}

	if (std::wcscmp(pszName, L"head") == 0) {
		Ctx.Kind = ElementKind::Head;
		Ctx.InHead = true;
	} else if (Ctx.InHead && std::wcscmp(pszName, L"style") == 0) {
		Ctx.Kind = ElementKind::Style;
		if (!Attributes.ID.empty()) {
			StyleProps Props = ResolveStyleRefs(Attributes.StyleRefs);
			Props.Merge(Attributes.Inline);
			m_StyleMap[Attributes.ID] = Props;
		}
	} else if (Ctx.InHead && std::wcscmp(pszName, L"region") == 0) {
		Ctx.Kind = ElementKind::Region;
		if (!Attributes.ID.empty()) {
			StyleProps Props = ResolveStyleRefs(Attributes.StyleRefs);
			Props.Merge(Attributes.Inline);
			m_RegionMap[Attributes.ID] = Props;
		}
	} else if (std::wcscmp(pszName, L"body") == 0
			|| (Ctx.InBody
				&& (std::wcscmp(pszName, L"div") == 0
					|| std::wcscmp(pszName, L"p") == 0
					|| std::wcscmp(pszName, L"span") == 0))) {
		Ctx.InBody = true;
		Ctx.Kind = std::wcscmp(pszName, L"p") == 0 ? ElementKind::Paragraph : ElementKind::Content;

		// 領域、参照したスタイル、要素自身の属性の順に適用する
		StyleProps Props;
		if (!Attributes.Region.empty()) {
			auto it = m_RegionMap.find(Attributes.Region);
			if (it != m_RegionMap.end())
				Props.Merge(it->second);
		}
		Props.Merge(ResolveStyleRefs(Attributes.StyleRefs));
		Props.Merge(Attributes.Inline);

		if (Props.FontSize > 0.0)
			Ctx.FontSize = Props.FontSize;
		else if (Props.FontPercent > 0.0 && Parent.FontSize > 0.0)
			Ctx.FontSize = Parent.FontSize * Props.FontPercent / 100.0;
		if (Props.HasRuby)
			Ctx.Ruby = Props.Ruby;

		if (Ctx.Kind == ElementKind::Paragraph && !m_fInParagraph) {
			m_ParagraphList.emplace_back();
			m_fInParagraph = true;
		}
	} else if (Ctx.InBody && std::wcscmp(pszName, L"br") == 0) {
		Ctx.Kind = ElementKind::Break;
		if (m_fInParagraph) {
			Run BreakRun;
			BreakRun.LineBreak = true;
			m_ParagraphList.back().push_back(BreakRun);
		}
	}

	m_ContextStack.push_back(Ctx);
}


void CDocumentParser::OnEndElement()
{
	if (m_ContextStack.empty())
		return;

	if (m_ContextStack.back().Kind == ElementKind::Paragraph)
		m_fInParagraph = false;
	m_ContextStack.pop_back();
}


void CDocumentParser::OnText(LPCWSTR pszText)
{
	if (!m_fInParagraph || m_ContextStack.empty() || pszText == nullptr || pszText[0] == L'\0')
		return;

	const Context &Ctx = m_ContextStack.back();
	std::vector<Run> &Paragraph = m_ParagraphList.back();

	if (!Paragraph.empty() && !Paragraph.back().LineBreak
			&& Paragraph.back().FontSize == Ctx.FontSize
			&& Paragraph.back().Ruby == (Ctx.Ruby == L"text")) {
		Paragraph.back().Text += pszText;
	} else {
		Run TextRun;
		TextRun.Text = pszText;
		TextRun.FontSize = Ctx.FontSize;
		TextRun.Ruby = Ctx.Ruby == L"text";
		Paragraph.push_back(std::move(TextRun));
	}
}


StyleProps CDocumentParser::ResolveStyleRefs(const std::wstring &Refs) const
{
	StyleProps Props;

	for (const std::wstring &ID : SplitBySpace(Refs)) {
		auto it = m_StyleMap.find(ID);
		if (it != m_StyleMap.end())
			Props.Merge(it->second);
	}

	return Props;
}


bool HasVisibleText(const std::wstring &Text)
{
	for (const wchar_t c : Text) {
		if (!IsXMLSpace(c))
			return true;
	}
	return false;
}


void AppendLine(std::wstring &Line, std::wstring *pText)
{
	if (!Line.empty()) {
		*pText += Line;
		*pText += L"\r\n";
		Line.clear();
	}
}


std::wstring CDocumentParser::GetText(bool fExcludeRuby) const
{
	double LargestFontSize = 0.0;
	for (const auto &Paragraph : m_ParagraphList) {
		for (const Run &e : Paragraph) {
			if (!e.LineBreak && e.FontSize > LargestFontSize && HasVisibleText(e.Text))
				LargestFontSize = e.FontSize;
		}
	}

	std::wstring Text;

	for (const auto &Paragraph : m_ParagraphList) {
		if (fExcludeRuby && LargestFontSize > 0.0) {
			double ParagraphFontSize = 0.0;
			for (const Run &e : Paragraph) {
				if (!e.LineBreak && HasVisibleText(e.Text))
					ParagraphFontSize = std::max(ParagraphFontSize, e.FontSize);
			}
			if (ParagraphFontSize > 0.0 && ParagraphFontSize <= LargestFontSize * RUBY_FONT_SIZE_RATIO) {
				TRACE(TEXT("TTML caption exclude ruby paragraph\n"));
				continue;
			}
		}

		// ARIB-TTML の xml:space は "default" なので、ASCII の空白類は1つの空白にまとめ、
		// 行頭と行末の空白は除く
		std::wstring Line;
		bool fPendingSpace = false;

		for (const Run &e : Paragraph) {
			if (e.LineBreak) {
				AppendLine(Line, &Text);
				fPendingSpace = false;
				continue;
			}
			if (fExcludeRuby && e.Ruby)
				continue;

			for (size_t i = 0; i < e.Text.length(); i++) {
				const wchar_t c = e.Text[i];
				if (IsXMLSpace(c)) {
					fPendingSpace = true;
					continue;
				}
				if (fPendingSpace && !Line.empty())
					Line += L' ';
				fPendingSpace = false;
				if (c >= 0xE000 && c <= 0xF8FF) {
					// 外字
					Line += L'〓';
				} else if (c >= 0xDB80 && c <= 0xDBFF) {
					// 補助私用領域の外字
					Line += L'〓';
					if (i + 1 < e.Text.length() && e.Text[i + 1] >= 0xDC00 && e.Text[i + 1] <= 0xDFFF)
						i++;
				} else {
					Line += c;
				}
			}
		}

		AppendLine(Line, &Text);
	}

	return Text;
}


} // namespace


bool ExtractText(const uint8_t *pData, size_t DataSize, bool fExcludeRuby, std::wstring *pText)
{
	if (pText == nullptr)
		return false;

	pText->clear();

	CDocumentParser Parser;
	if (!Parser.Parse(pData, DataSize))
		return false;

	*pText = Parser.GetText(fExcludeRuby);

	return true;
}


} // namespace TTMLCaption

} // namespace TVTest
