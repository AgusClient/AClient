/* Copyright © 2026 BestProject Team */
#include "asset_catalog.h"

#include "better_preview.h"

#include <base/hash.h>
#include <base/io.h>
#include <base/secure.h>
#include <base/str.h>
#include <base/time.h>
#include <base/windows.h>

#include <engine/client.h>
#include <engine/engine.h>
#include <engine/gfx/image_loader.h>
#include <engine/gfx/image_manipulation.h>
#include <engine/http.h>
#include <engine/shared/config.h>
#include <engine/shared/jobs.h>
#include <engine/shared/json.h>
#include <engine/storage.h>

#include <generated/client_data.h>

#include <game/client/components/menus.h>
#include <game/client/gameclient.h>
#include <game/client/ui_listbox.h>
#include <game/editor/editor.h>
#include <game/editor/mapitems/image.h>
#include <game/localization.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <compare>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(CONF_FAMILY_WINDOWS)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace
{
	constexpr char HOST[] = "https://teedata.net";
	constexpr int CATALOG_PAGE_SIZE = 100;
	constexpr int RESULTS_PER_PAGE = 24;
	constexpr size_t MAX_REQUEST_URL_LENGTH = 255;
	constexpr int MAX_PAGES = 25;
	constexpr int MAX_INDEX_BYTES = 2 * 1024 * 1024;
	constexpr int MAX_THUMB_BYTES = 1024 * 1024;
	constexpr int MAX_ASSET_BYTES = 8 * 1024 * 1024;
	constexpr int MAX_PREVIEWS = 96;
	constexpr int MAX_INSTALLS = 2;
	constexpr int MAX_INSTALL_QUEUE = 8;
	constexpr int64_t PREVIEW_RETRY_DELAY = 30 * time_freq();

	enum ESource
	{
		SOURCE_ACLIENT,
		SOURCE_TEEDATA,
		NUM_SOURCES,
	};

	enum ECategory
	{
		GAME,
		EMOTICONS,
		PARTICLES,
		ENTITIES,
		MAPRES,
		AC_GAME,
		AC_ENTITIES,
		NUM_CATEGORIES,
	};

	struct SCategory
	{
		const char *m_pApi;
		const char *m_pRemote;
		const char *m_pLocal;
		const char *m_pLabel;
	};

	constexpr SCategory aCategories[] = {
		{"gameskin", "gameskins", "game", "Game"},
		{"emoticon", "emoticons", "emoticons", "Emoji"},
		{"particle", "particles", "particles", "Particles"},
		{"entity", "entities", "entities", "Entities"},
		{"mapres", "mapres", "downloaded", "Map Assets Catalog"},
		{"ac_gameskin", "gameskins", "game", "Gameskins"},
		{"ac_entity", "entities", "entities", "Entities"},
	};

	constexpr bool IsAClientCategory(int Category)
	{
		return Category == AC_GAME || Category == AC_ENTITIES;
	}

	constexpr int BaseCategory(int Category)
	{
		if(Category == AC_GAME)
			return GAME;
		if(Category == AC_ENTITIES)
			return ENTITIES;
		return Category;
	}

	int64_t StableAssetId(std::string_view Name)
	{
		uint64_t Hash = 14695981039346656037ULL;
		for(unsigned char Ch : Name)
		{
			Hash ^= Ch;
			Hash *= 1099511628211ULL;
		}
		const int64_t Id = static_cast<int64_t>(Hash & 0x7fffffffffffffffULL);
		return Id == 0 ? 1 : Id;
	}

	bool IsValidAClientAssetStem(std::string_view Stem)
	{
		return !Stem.empty() && Stem.size() < 50 && Stem != "default" &&
		       Stem.find('/') == std::string_view::npos &&
		       Stem.find('\\') == std::string_view::npos &&
		       Stem.find("..") == std::string_view::npos;
	}

	std::string EncodePathSegment(std::string_view Value)
	{
		static constexpr char HEX[] = "0123456789ABCDEF";
		std::string Out;
		Out.reserve(Value.size());
		for(unsigned char Ch : Value)
		{
			const bool Unreserved = (Ch >= 'A' && Ch <= 'Z') || (Ch >= 'a' && Ch <= 'z') || (Ch >= '0' && Ch <= '9') ||
						Ch == '-' || Ch == '_' || Ch == '.' || Ch == '~';
			if(Unreserved)
				Out.push_back(static_cast<char>(Ch));
			else
			{
				Out.push_back('%');
				Out.push_back(HEX[(Ch >> 4) & 0x0f]);
				Out.push_back(HEX[Ch & 0x0f]);
			}
		}
		return Out;
	}

	bool ParseGitHubRawUrl(const char *pUrl, std::string &OutBaseUrl, std::string &OutApiTreesUrl)
	{
		OutBaseUrl.clear();
		OutApiTreesUrl.clear();
		if(!pUrl || !pUrl[0])
			return false;
		std::string Base = pUrl;
		if(!Base.empty() && Base.back() != '/')
			Base.push_back('/');
		if(Base.rfind("https://", 0) != 0)
			return false;
		OutBaseUrl = Base;

		static constexpr std::string_view RawPrefix = "https://raw.githubusercontent.com/";
		if(Base.rfind(RawPrefix, 0) != 0)
			return true;

		std::string_view Rest(Base.data() + RawPrefix.size(), Base.size() - RawPrefix.size());
		std::vector<std::string_view> vParts;
		while(!Rest.empty())
		{
			const size_t Slash = Rest.find('/');
			const std::string_view Part = Slash == std::string_view::npos ? Rest : Rest.substr(0, Slash);
			if(!Part.empty())
				vParts.push_back(Part);
			if(Slash == std::string_view::npos)
				break;
			Rest.remove_prefix(Slash + 1);
		}
		if(vParts.size() < 3)
			return true;

		const std::string_view Owner = vParts[0];
		const std::string_view Repo = vParts[1];
		std::string_view Branch = vParts[2];
		if(Branch == "refs" && vParts.size() >= 5 && vParts[3] == "heads")
			Branch = vParts[4];
		if(!Owner.empty() && !Repo.empty() && !Branch.empty())
		{
			OutApiTreesUrl = "https://api.github.com/repos/";
			OutApiTreesUrl += Owner;
			OutApiTreesUrl += '/';
			OutApiTreesUrl += Repo;
			OutApiTreesUrl += "/git/trees/";
			OutApiTreesUrl += EncodePathSegment(Branch);
			OutApiTreesUrl += "?recursive=1";
		}
		return true;
	}

	struct SKey
	{
		int m_Category = 0;
		int64_t m_Id = 0;
		auto operator<=>(const SKey &) const = default;
	};

	struct SAsset
	{
		SKey m_Key;
		int64_t m_AuthorId = 0;
		std::string m_Name;
		std::string m_CustomFileName;
		std::string m_Author;
		std::string m_SearchName;
		std::string m_SearchAuthor;
		std::string m_FileUrl;
		std::string m_ThumbUrl;
		std::string m_Created;
		std::string m_Checksum;
		MD5_DIGEST m_Digest{};
		int64_t m_Downloads = 0;
		int m_Likes = 0;
		int m_Width = 0;
		int m_Height = 0;
		int m_Size = 0;
		bool m_Installed = false;

		std::string FileName() const
		{
			if(!m_CustomFileName.empty())
				return m_CustomFileName;
			return "teedata-" + std::to_string(m_Key.m_Id) + '-' + m_Checksum.substr(0, 16);
		}

		std::string Folder() const
		{
			return std::string(m_Key.m_Category == MAPRES ? "mapres/" : "assets/") + aCategories[m_Key.m_Category].m_pLocal;
		}

		std::string RelativePath() const
		{
			return Folder() + '/' + FileName() + ".png";
		}

		std::string ReceiptPath() const
		{
			return Folder() + "/." + FileName() + ".sha256";
		}
	};

	std::string DisplayString(const json_value *pString, size_t MaxBytes)
	{
		if(pString->type != json_string || pString->u.string.length > MaxBytes)
			return {};
		std::string Text;
		const char *pCur = pString->u.string.ptr;
		while(*pCur)
		{
			const char *pStart = pCur;
			const int Code = str_utf8_decode(&pCur);
			if(Code >= 0x20 && Code != 0x7F)
				Text.append(pStart, pCur - pStart);
		}
		return Text;
	}

	std::string Normalize(std::string_view Text)
	{
		std::string Result;
		bool Separator = false;
		for(const char *pCur = Text.data(); pCur != Text.data() + Text.size() && *pCur;)
		{
			const int Code = str_utf8_decode(&pCur);
			const bool AsciiWord = (Code >= 'a' && Code <= 'z') || (Code >= 'A' && Code <= 'Z') || (Code >= '0' && Code <= '9');
			if(!AsciiWord && (Code < 0x80 || str_utf8_isspace(Code) || (Code >= 0x2010 && Code <= 0x2027)))
			{
				Separator = !Result.empty();
				continue;
			}
			if(Separator)
				Result.push_back(' ');
			Separator = false;
			char aBytes[4];
			const int Length = str_utf8_encode(aBytes, str_utf8_tolower_codepoint(Code));
			Result.append(aBytes, Length);
		}
		return Result;
	}

	std::vector<std::string_view> Tokens(std::string_view Text)
	{
		std::vector<std::string_view> vTokens;
		while(!Text.empty())
		{
			const size_t End = Text.find(' ');
			vTokens.push_back(Text.substr(0, End));
			if(End == std::string_view::npos)
				break;
			Text.remove_prefix(End + 1);
		}
		return vTokens;
	}

	bool CloseToken(std::string_view A, std::string_view B)
	{
		if(A.size() < 4 || A.size() > B.size() + 1 || B.size() > A.size() + 1)
			return false;
		if(A.size() > B.size())
			std::swap(A, B);
		while(!A.empty() && A.front() == B.front())
		{
			A.remove_prefix(1);
			B.remove_prefix(1);
		}
		if(A.empty())
			return true;
		if(A.size() < B.size())
			return A == B.substr(1);
		return A.substr(1) == B.substr(1) ||
		       (A.size() > 1 && A[0] == B[1] && A[1] == B[0] && A.substr(2) == B.substr(2));
	}

	int Score(const SAsset &Asset, std::string_view Query, const std::vector<std::string_view> &vQuery)
	{
		if(Query.empty())
			return 0;
		const std::string_view Name = Asset.m_SearchName;
		const std::string_view Author = Asset.m_SearchAuthor;
		if(Name == Query)
			return 10000;
		if(Author == Query)
			return 9500;
		if(Name.starts_with(Query))
			return 9000;
		if(Author.starts_with(Query))
			return 8500;
		if(Name.find(Query) != std::string_view::npos)
			return 8000;
		if(Author.find(Query) != std::string_view::npos)
			return 7500;
		const auto vName = Tokens(Name);
		const auto vAuthor = Tokens(Author);
		int Total = 0;
		for(std::string_view Token : vQuery)
		{
			int Best = 0;
			for(std::string_view Part : vName)
				Best = std::max(Best, Part == Token ? 90 : Part.starts_with(Token)            ? 75 :
								   Part.find(Token) != std::string_view::npos ? 55 :
								   CloseToken(Token, Part)                    ? 15 :
														0);
			for(std::string_view Part : vAuthor)
				Best = std::max(Best, Part == Token ? 85 : Part.starts_with(Token)            ? 70 :
								   Part.find(Token) != std::string_view::npos ? 50 :
								   CloseToken(Token, Part)                    ? 10 :
														0);
			if(!Best)
				return -1;
			Total += Best;
		}
		return Total;
	}

	std::string AssetUrl(std::string_view Path, int Category)
	{
		const std::string Prefix = std::string("/") + aCategories[Category].m_pRemote + '/';
		if(Path.size() > 560 || !Path.starts_with(Prefix) || !Path.ends_with(".png"))
			return {};
		std::string_view Remaining = Path.substr(1);
		std::string Url = std::string(HOST) + "/databasev2";
		while(!Remaining.empty())
		{
			const size_t Slash = Remaining.find('/');
			const std::string_view Segment = Remaining.substr(0, Slash);
			if(Segment.empty() || Segment == "." || Segment == "..")
				return {};
			std::string Encoded;
			for(unsigned char C : Segment)
			{
				if(C <= 0x20 && C != ' ')
					return {};
				if(C == 0x7F || C == '\\' || C == '%' || C == '?' || C == '#')
					return {};
				if((C >= '0' && C <= '9') || (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || C == '-' || C == '_' || C == '.' || C == '~')
					Encoded.push_back(C);
				else
				{
					constexpr char aHex[] = "0123456789ABCDEF";
					Encoded.push_back('%');
					Encoded.push_back(aHex[C >> 4]);
					Encoded.push_back(aHex[C & 0x0F]);
				}
			}
			Url += '/' + Encoded;
			if(Slash == std::string_view::npos)
				break;
			Remaining.remove_prefix(Slash + 1);
		}
		return Url.size() <= MAX_REQUEST_URL_LENGTH ? Url : std::string();
	}

	std::shared_ptr<IHttpRequest> Request(IHttp &Http, const char *pUrl, int MaxBytes, HTTPLOG Log = HTTPLOG::NONE, const char *pAcceptHeader = nullptr)
	{
		auto pGet = HttpGet(pUrl);
		pGet->Timeout(CTimeout{3500, 15000, 500, 5});
		pGet->MaxResponseSize(MaxBytes);
		pGet->LogProgress(Log);
		pGet->AllowHttp(false);
		pGet->FollowRedirects(false);
		if(pAcceptHeader && pAcceptHeader[0])
			pGet->HeaderString("Accept", pAcceptHeader);
		std::shared_ptr<IHttpRequest> pRequest(std::move(pGet));
		Http.Run(pRequest);
		return pRequest;
	}

	bool HttpOk(const IHttpRequest &Request)
	{
		return Request.State() == EHttpState::DONE && Request.StatusCode() == 200;
	}

	bool FileMatches(IStorage &Storage, const SAsset &Asset, const SHA256_DIGEST &Digest, std::vector<uint8_t> *pVerified = nullptr)
	{
		IOHANDLE File = Storage.OpenFile(Asset.RelativePath().c_str(), IOFLAG_READ, IStorage::TYPE_SAVE);
		if(!File)
			return false;
		const int64_t Size = io_length(File);
		bool Same = Size > 0 && Size <= MAX_ASSET_BYTES;
		if(Same)
		{
			std::vector<uint8_t> vBytes(Size);
			Same = io_read(File, vBytes.data(), vBytes.size()) == vBytes.size() && sha256(vBytes.data(), vBytes.size()) == Digest;
			if(Same && pVerified)
				*pVerified = std::move(vBytes);
		}
		io_close(File);
		return Same;
	}

	bool ReadReceipt(IStorage &Storage, const SAsset &Asset, SHA256_DIGEST &Digest)
	{
		IOHANDLE File = Storage.OpenFile(Asset.ReceiptPath().c_str(), IOFLAG_READ, IStorage::TYPE_SAVE);
		if(!File)
			return false;
		char aDigest[SHA256_MAXSTRSIZE] = {};
		const bool Complete = io_length(File) == SHA256_MAXSTRSIZE - 1 && io_read(File, aDigest, SHA256_MAXSTRSIZE - 1) == SHA256_MAXSTRSIZE - 1;
		io_close(File);
		return Complete && sha256_from_str(&Digest, aDigest) == 0;
	}

	std::string InstalledAssetPath(IStorage &Storage, const SAsset &Asset)
	{
		if(IsAClientCategory(Asset.m_Key.m_Category))
		{
			const std::string FileName = Asset.FileName();
			if(FileName.empty())
				return {};
			if(Asset.m_Key.m_Category == AC_GAME)
			{
				const std::array<std::string, 3> aCandidates = {
					"assets/game/" + FileName + ".png",
					"assets/game/" + FileName + "/game.png",
					"downloaded_gameskins/" + FileName + ".png",
				};
				for(const std::string &Candidate : aCandidates)
				{
					if(Storage.FileExists(Candidate.c_str(), IStorage::TYPE_ALL))
						return Candidate;
				}
				return {};
			}
			const std::array<std::string, 4> aCandidates = {
				"assets/entities/" + FileName + "/ddnet.png",
				"assets/entities/" + FileName + ".png",
				"assets/entities/" + FileName + "/vanilla.png",
				"downloaded_entities/" + FileName + ".png",
			};
			for(const std::string &Candidate : aCandidates)
			{
				if(Storage.FileExists(Candidate.c_str(), IStorage::TYPE_ALL))
					return Candidate;
			}
			return {};
		}
		SHA256_DIGEST Digest;
		return ReadReceipt(Storage, Asset, Digest) && FileMatches(Storage, Asset, Digest) ? Asset.RelativePath() : std::string();
	}

	bool CheckInstalled(IStorage &Storage, const SAsset &Asset)
	{
		return !InstalledAssetPath(Storage, Asset).empty();
	}

	class CCheckInstalledJob : public IJob
	{
		IStorage &m_Storage;

		void Run() override
		{
			m_Valid = CheckInstalled(m_Storage, m_Asset);
		}

	public:
		const SAsset m_Asset;
		bool m_Valid = false;

		CCheckInstalledJob(IStorage &Storage, const SAsset &Asset) :
			m_Storage(Storage),
			m_Asset(Asset)
		{
			Abortable(true);
		}
	};

	bool ShallowJson(const uint8_t *pData, size_t Size)
	{
		int Depth = 0;
		bool Quoted = false;
		for(size_t i = 0; i < Size; ++i)
		{
			const char C = pData[i];
			if(Quoted && C == '\\')
				++i;
			else if(C == '"')
				Quoted = !Quoted;
			else if(!Quoted && (C == '[' || C == '{') && ++Depth > 16)
				return false;
			else if(!Quoted && (C == ']' || C == '}') && --Depth < 0)
				return false;
		}
		return !Quoted && Depth == 0;
	}

	int64_t JsonInt(const json_value *pNode, int64_t Fallback = 0)
	{
		return pNode->type == json_integer ? pNode->u.integer : Fallback;
	}

	std::string_view JsonString(const json_value *pNode)
	{
		return pNode->type == json_string ? std::string_view(pNode->u.string.ptr, pNode->u.string.length) : std::string_view();
	}

	class CIndexJob : public IJob
	{
		IStorage &m_Storage;
		int m_Category;
		std::shared_ptr<IHttpRequest> m_pRequest;
		bool m_IsReadmeFallback = false;
		std::string m_BaseUrl;

		void ParseTeeData(const unsigned char *pData, size_t Size)
		{
			if(Size == 0 || !ShallowJson(pData, Size))
				return;
			json_settings Settings{};
			Settings.max_memory = 8 * 1024 * 1024;
			char aError[json_error_max];
			std::unique_ptr<json_value, decltype(&json_value_free)> pJson(JsonParseEx(&Settings, reinterpret_cast<const char *>(pData), Size, aError), json_value_free);
			if(!pJson || pJson->type != json_object)
				return;
			const json_value *pResult = json_object_get(pJson.get(), "result");
			const json_value *pItems = json_object_get(pResult, "items");
			const int64_t Total = JsonInt(json_object_get(pResult, "totalCount"), -1);
			if(pItems->type != json_array || json_array_length(pItems) > CATALOG_PAGE_SIZE || Total < 0)
				return;
			m_Total = Total;
			m_Count = json_array_length(pItems);
			for(int i = 0; i < m_Count; ++i)
			{
				const json_value *pItem = json_array_get(pItems, i);
				if(JsonString(json_object_get(pItem, "status")) != "accepted")
					continue;
				SAsset Asset;
				Asset.m_Key = {m_Category, JsonInt(json_object_get(pItem, "id"))};
				Asset.m_Name = DisplayString(json_object_get(pItem, "name"), 180);
				const json_value *pAuthor = json_object_get(pItem, "author");
				Asset.m_AuthorId = JsonInt(json_object_get(pAuthor, "id"));
				Asset.m_Author = DisplayString(json_object_get(pAuthor, "name"), 120);
				Asset.m_Created = DisplayString(json_object_get(pItem, "created_at"), 40);
				Asset.m_Downloads = JsonInt(json_object_get(json_object_get(pItem, "_count"), "downloads"));
				const auto File = JsonString(json_object_get(pItem, "file_path"));
				Asset.m_FileUrl = AssetUrl(File, m_Category);
				Asset.m_ThumbUrl = AssetUrl(JsonString(json_object_get(pItem, "thumbnail_path")), m_Category);
				const auto Checksum = JsonString(json_object_get(pItem, "checksum"));
				const int64_t Bytes = JsonInt(json_object_get(pItem, "size"));
				const int64_t Width = JsonInt(json_object_get(pItem, "width"));
				const int64_t Height = JsonInt(json_object_get(pItem, "height"));
				if(Asset.m_Key.m_Id <= 0 || Asset.m_Name.empty() || Asset.m_FileUrl.empty() ||
					Checksum.size() != MD5_MAXSTRSIZE - 1 ||
					!std::all_of(Checksum.begin(), Checksum.end(), [](char C) { return (C >= '0' && C <= '9') || (C >= 'a' && C <= 'f'); }) ||
					Bytes <= 0 || Bytes > MAX_ASSET_BYTES || Width <= 0 || Width > 4096 || Height <= 0 || Height > 4096 || Width * Height > 8 * 1024 * 1024)
					continue;
				Asset.m_Checksum = Checksum;
				if(md5_from_str(&Asset.m_Digest, Asset.m_Checksum.c_str()) != 0)
					continue;
				Asset.m_Size = Bytes;
				Asset.m_Width = Width;
				Asset.m_Height = Height;
				Asset.m_SearchName = Normalize(Asset.m_Name);
				Asset.m_SearchAuthor = Normalize(Asset.m_Author);
				Asset.m_Installed = CheckInstalled(m_Storage, Asset);
				m_vAssets.push_back(std::move(Asset));
			}
		}

		void AddAClientAsset(std::string_view Stem, std::string_view Checksum, int SizeBytes)
		{
			if(!IsValidAClientAssetStem(Stem) || m_BaseUrl.empty())
				return;
			const std::string Url = m_BaseUrl + EncodePathSegment(Stem) + ".png";
			if(Url.size() > MAX_REQUEST_URL_LENGTH)
				return;
			SAsset Asset;
			Asset.m_Key = {m_Category, StableAssetId(Stem)};
			Asset.m_Name = std::string(Stem);
			Asset.m_CustomFileName = std::string(Stem);
			Asset.m_Author = "AClient DB";
			Asset.m_FileUrl = Url;
			Asset.m_ThumbUrl = Url;
			Asset.m_Checksum = Checksum.empty() ? Url : std::string(Checksum);
			Asset.m_Size = SizeBytes;
			Asset.m_SearchName = Normalize(Asset.m_Name);
			Asset.m_SearchAuthor = Normalize(Asset.m_Author);
			Asset.m_Installed = CheckInstalled(m_Storage, Asset);
			m_vAssets.push_back(std::move(Asset));
		}

		void ParseAClientTree(const unsigned char *pData, size_t Size)
		{
			if(Size == 0 || !ShallowJson(pData, Size))
				return;
			json_settings Settings{};
			Settings.max_memory = 16 * 1024 * 1024;
			char aError[json_error_max];
			std::unique_ptr<json_value, decltype(&json_value_free)> pJson(JsonParseEx(&Settings, reinterpret_cast<const char *>(pData), Size, aError), json_value_free);
			if(!pJson || pJson->type != json_object)
				return;
			const json_value *pTruncated = json_object_get(pJson.get(), "truncated");
			if(pTruncated->type == json_boolean && pTruncated->u.boolean != 0)
				return;
			const json_value *pTree = json_object_get(pJson.get(), "tree");
			if(pTree->type != json_array)
				return;
			const unsigned int Len = json_array_length(pTree);
			for(unsigned int i = 0; i < Len; ++i)
			{
				const json_value *pItem = json_array_get(pTree, i);
				if(JsonString(json_object_get(pItem, "type")) != "blob")
					continue;
				const std::string_view Path = JsonString(json_object_get(pItem, "path"));
				if(Path.size() <= 4 || Path.substr(Path.size() - 4) != ".png")
					continue;
				const int64_t Bytes = JsonInt(json_object_get(pItem, "size"));
				if(Bytes <= 0 || Bytes > MAX_ASSET_BYTES)
					continue;
				const std::string_view Stem = Path.substr(0, Path.size() - 4);
				AddAClientAsset(Stem, JsonString(json_object_get(pItem, "sha")), static_cast<int>(Bytes));
			}
			m_Total = static_cast<int>(m_vAssets.size());
			m_Count = static_cast<int>(m_vAssets.size());
		}

		void ParseAClientReadme(const unsigned char *pData, size_t Size)
		{
			if(Size == 0)
				return;
			const std::string_view Text(reinterpret_cast<const char *>(pData), Size);
			size_t Pos = 0;
			while(Pos < Text.size())
			{
				size_t End = Text.find('\n', Pos);
				if(End == std::string_view::npos)
					End = Text.size();
				std::string_view Line = Text.substr(Pos, End - Pos);
				if(!Line.empty() && Line.back() == '\r')
					Line.remove_suffix(1);
				const size_t First = Line.find_first_not_of(" \t");
				if(First != std::string_view::npos)
				{
					Line.remove_prefix(First);
					if(Line.rfind("- ", 0) == 0 || Line.rfind("* ", 0) == 0)
					{
						const size_t Tick1 = Line.find('`');
						const size_t Tick2 = Tick1 != std::string_view::npos ? Line.find('`', Tick1 + 1) : std::string_view::npos;
						if(Tick1 != std::string_view::npos && Tick2 != std::string_view::npos && Tick2 > Tick1 + 5)
						{
							const std::string_view File = Line.substr(Tick1 + 1, Tick2 - Tick1 - 1);
							if(File.size() > 4 && File.substr(File.size() - 4) == ".png")
							{
								const std::string_view Stem = File.substr(0, File.size() - 4);
								AddAClientAsset(Stem, std::string_view(), 0);
							}
						}
					}
				}
				Pos = End + 1;
			}
			m_Total = static_cast<int>(m_vAssets.size());
			m_Count = static_cast<int>(m_vAssets.size());
		}

		void Run() override
		{
			unsigned char *pData;
			size_t Size;
			m_pRequest->Result(&pData, &Size);
			if(IsAClientCategory(m_Category))
			{
				if(m_IsReadmeFallback)
					ParseAClientReadme(pData, Size);
				else
					ParseAClientTree(pData, Size);
				return;
			}
			ParseTeeData(pData, Size);
		}

	public:
		CIndexJob(IStorage &Storage, int Category, std::shared_ptr<IHttpRequest> pRequest, bool IsReadmeFallback = false, std::string BaseUrl = {}) :
			m_Storage(Storage),
			m_Category(Category),
			m_pRequest(std::move(pRequest)),
			m_IsReadmeFallback(IsReadmeFallback),
			m_BaseUrl(std::move(BaseUrl))
		{
			Abortable(true);
		}
		int64_t m_Total = -1;
		int m_Count = 0;
		std::vector<SAsset> m_vAssets;
	};

	uint32_t ReadU32(const uint8_t *pData)
	{
		return (uint32_t(pData[0]) << 24) | (uint32_t(pData[1]) << 16) | (uint32_t(pData[2]) << 8) | pData[3];
	}

	bool CheckSpriteLayout(const SAsset &Asset, const CImageInfo &Image)
	{
		if(Asset.m_Width > 0 && Asset.m_Height > 0 &&
			(Image.m_Width != static_cast<unsigned>(Asset.m_Width) || Image.m_Height != static_cast<unsigned>(Asset.m_Height)))
			return false;
		const int Base = BaseCategory(Asset.m_Key.m_Category);
		if(Base == MAPRES)
			return true;
		if(IsAClientCategory(Asset.m_Key.m_Category))
		{
			if(Image.m_Format != CImageInfo::FORMAT_RGBA && Image.m_Format != CImageInfo::FORMAT_RGB)
				return false;
		}
		else if(Image.m_Format != CImageInfo::FORMAT_RGBA)
			return false;
		if(Base == ENTITIES)
			return Image.m_Width % 16 == 0 && Image.m_Height % 16 == 0;
		const int Sprite = Base == GAME      ? SPRITE_HEALTH_FULL :
				   Base == EMOTICONS ? SPRITE_OOP :
						       SPRITE_PART_SLICE;
		const auto &Set = *g_pData->m_aSprites[Sprite].m_pSet;
		return Image.m_Width % Set.m_Gridx == 0 && Image.m_Height % Set.m_Gridy == 0;
	}

	bool DecodePng(const uint8_t *pData, size_t Size, CImageInfo &Image, std::vector<uint8_t> *pFiltered = nullptr)
	{
		constexpr uint8_t aSignature[] = {137, 80, 78, 71, 13, 10, 26, 10};
		if(Size < 45 || Size > MAX_ASSET_BYTES || std::memcmp(pData, aSignature, sizeof(aSignature)) != 0 ||
			ReadU32(pData + 8) != 13 || std::memcmp(pData + 12, "IHDR", 4) != 0)
			return false;
		const uint32_t Width = ReadU32(pData + 16);
		const uint32_t Height = ReadU32(pData + 20);
		if(Width == 0 || Width > 4096 || Height == 0 || Height > 4096 || uint64_t(Width) * Height > 8 * 1024 * 1024)
			return false;
		std::vector<uint8_t> vFiltered(pData, pData + 33);
		bool HasEnd = false;
		bool HasData = false;
		for(size_t Offset = 33; Size - Offset >= 12;)
		{
			const size_t Count = ReadU32(pData + Offset);
			if(Count > Size - Offset - 12)
				return false;
			const std::string_view Type(reinterpret_cast<const char *>(pData + Offset + 4), 4);
			const size_t Next = Offset + Count + 12;
			if(Type == "IDAT")
				HasData = true;
			if(Type == "IEND")
			{
				if(Count != 0 || Next != Size || ReadU32(pData + Offset + 8) != 0xae426082)
					return false;
				HasEnd = true;
			}
			if(Type == "IDAT" || Type == "PLTE" || Type == "IEND" || Type == "tRNS")
				vFiltered.insert(vFiltered.end(), pData + Offset, pData + Next);
			else if((Type[0] & 32) == 0)
				return false;
			Offset = Next;
		}
		if(!HasEnd || !HasData)
			return false;
		CByteBufferReader Reader(vFiltered.data(), vFiltered.size());
		int Incompatible = 0;
		if(!CImageLoader::LoadPng(Reader, "TeeData asset", Image, Incompatible))
			return false;
		if(pFiltered)
			*pFiltered = std::move(vFiltered);
		return true;
	}

	class CReadMapImageJob : public IJob
	{
		IStorage &m_Storage;
		const SAsset m_Asset;

		void Run() override
		{
			SHA256_DIGEST Digest;
			std::vector<uint8_t> vPng;
			CImageInfo Image;
			if(!ReadReceipt(m_Storage, m_Asset, Digest) || !FileMatches(m_Storage, m_Asset, Digest, &vPng) ||
				!DecodePng(vPng.data(), vPng.size(), Image) || !CheckSpriteLayout(m_Asset, Image))
				return;
			ConvertToRgba(Image);
			DilateImage(Image);
			m_Image = std::move(Image);
		}

	public:
		CImageInfo m_Image;

		CReadMapImageJob(IStorage &Storage, const SAsset &Asset) :
			m_Storage(Storage),
			m_Asset(Asset)
		{
			Abortable(true);
		}
	};

	enum class EInstall
	{
		NONE,
		QUEUED,
		DOWNLOADING,
		VALIDATING,
		INSTALLED,
		CANCELLED,
		FAILED,
		INVALID,
		CONFLICT,
	};

	bool PublishFile(IStorage &Storage, const std::string &Folder, const std::string &RelPath, const void *pBytes, size_t Size, const std::atomic<bool> &Cancelled)
	{
		char aToken[25];
		secure_random_password(aToken, sizeof(aToken), 24);
		const std::string Temp = Folder + "/.teedata-" + aToken + ".tmp";
		char aTemp[IO_MAX_PATH_LENGTH], aDest[IO_MAX_PATH_LENGTH];
		Storage.GetCompletePath(IStorage::TYPE_SAVE, Temp.c_str(), aTemp, sizeof(aTemp));
		Storage.GetCompletePath(IStorage::TYPE_SAVE, RelPath.c_str(), aDest, sizeof(aDest));
#if defined(CONF_FAMILY_WINDOWS)
		IOHANDLE File = _wfopen(windows_utf8_to_wide(aTemp).c_str(), L"wbx");
#else
		IOHANDLE File = std::fopen(aTemp, "wbx");
#endif
		if(!File)
			return false;
		const bool Written = io_write(File, pBytes, Size) == Size && io_sync(File) == 0;
		const bool Closed = io_close(File) == 0;
		bool Published = false;
		if(Written && Closed && !Cancelled)
		{
#if defined(CONF_FAMILY_WINDOWS)
			if(MoveFileW(windows_utf8_to_wide(aTemp).c_str(), windows_utf8_to_wide(aDest).c_str()))
				return true;
#else
			Published = link(aTemp, aDest) == 0;
#endif
		}
		Storage.RemoveFile(Temp.c_str(), IStorage::TYPE_SAVE);
		return Published;
	}

	EInstall SaveAsset(IStorage &Storage, const SAsset &Asset, const std::vector<uint8_t> &vPng, const std::atomic<bool> &Cancelled)
	{
		if(Cancelled)
			return EInstall::CANCELLED;
		const std::string Folder = Asset.Folder();
		const std::string RelPath = Asset.RelativePath();
		const std::string ReceiptPath = Asset.ReceiptPath();
		if(Storage.FolderExists((Folder + '/' + Asset.FileName()).c_str(), IStorage::TYPE_ALL))
			return EInstall::CONFLICT;
		const SHA256_DIGEST Digest = sha256(vPng.data(), vPng.size());
		if(IsAClientCategory(Asset.m_Key.m_Category))
		{
			if(Storage.FileExists(RelPath.c_str(), IStorage::TYPE_ALL))
				return FileMatches(Storage, Asset, Digest) ? EInstall::INSTALLED : EInstall::CONFLICT;
			if(!Storage.CreateFolder("assets", IStorage::TYPE_SAVE) || !Storage.CreateFolder(Folder.c_str(), IStorage::TYPE_SAVE))
				return EInstall::FAILED;
			if(PublishFile(Storage, Folder, RelPath, vPng.data(), vPng.size(), Cancelled) || FileMatches(Storage, Asset, Digest))
				return EInstall::INSTALLED;
			if(Cancelled)
				return EInstall::CANCELLED;
			return Storage.FileExists(RelPath.c_str(), IStorage::TYPE_ALL) ? EInstall::CONFLICT : EInstall::FAILED;
		}
		const bool HasReceipt = Storage.FileExists(ReceiptPath.c_str(), IStorage::TYPE_SAVE);
		const bool HasAsset = Storage.FileExists(RelPath.c_str(), IStorage::TYPE_ALL);
		SHA256_DIGEST StoredDigest;
		if((HasReceipt && (!ReadReceipt(Storage, Asset, StoredDigest) || StoredDigest != Digest)) ||
			(HasAsset && !FileMatches(Storage, Asset, Digest)))
			return EInstall::CONFLICT;
		if(!Storage.CreateFolder(Asset.m_Key.m_Category == MAPRES ? "mapres" : "assets", IStorage::TYPE_SAVE) || !Storage.CreateFolder(Folder.c_str(), IStorage::TYPE_SAVE))
			return EInstall::FAILED;
		bool WroteReceipt = false;
		if(!HasReceipt)
		{
			char aDigest[SHA256_MAXSTRSIZE];
			sha256_str(Digest, aDigest, sizeof(aDigest));
			WroteReceipt = PublishFile(Storage, Folder, ReceiptPath, aDigest, sizeof(aDigest) - 1, Cancelled);
			if(!WroteReceipt && (!ReadReceipt(Storage, Asset, StoredDigest) || StoredDigest != Digest))
			{
				if(Cancelled)
					return EInstall::CANCELLED;
				return Storage.FileExists(ReceiptPath.c_str(), IStorage::TYPE_SAVE) ? EInstall::CONFLICT : EInstall::FAILED;
			}
		}
		if(HasAsset || PublishFile(Storage, Folder, RelPath, vPng.data(), vPng.size(), Cancelled) || FileMatches(Storage, Asset, Digest))
			return EInstall::INSTALLED;
		if(Cancelled)
			return EInstall::CANCELLED;
		return Storage.FileExists(RelPath.c_str(), IStorage::TYPE_ALL) ? EInstall::CONFLICT : EInstall::FAILED;
	}

	class CImageJob : public IJob
	{
		IStorage &m_Storage;
		const SAsset m_Asset;
		std::shared_ptr<IHttpRequest> m_pRequest;
		const bool m_Install;
		const bool m_Detail;

		void Run() override
		{
			if(m_Cancelled)
				return;
			unsigned char *pData;
			size_t Size;
			m_pRequest->Result(&pData, &Size);
			const bool IsAClient = IsAClientCategory(m_Asset.m_Key.m_Category);
			if(m_Install && !IsAClient && (Size != static_cast<size_t>(m_Asset.m_Size) || md5(pData, Size) != m_Asset.m_Digest))
				return;
			CImageInfo Image;
			std::vector<uint8_t> vFiltered;
			if(!DecodePng(pData, Size, Image, m_Install ? &vFiltered : nullptr))
				return;
			if(m_Install)
			{
				if(CheckSpriteLayout(m_Asset, Image))
					m_Result = SaveAsset(m_Storage, m_Asset, vFiltered, m_Cancelled);
			}
			else
			{
				if(m_Detail && !IsAClient && (Size != static_cast<size_t>(m_Asset.m_Size) || md5(pData, Size) != m_Asset.m_Digest || !CheckSpriteLayout(m_Asset, Image)))
					return;
				ConvertToRgba(Image);
				const size_t MaxDimension = IsAClient ? 512 : (m_Detail ? 768 : 256);
				const size_t Longest = std::max(Image.m_Width, Image.m_Height);
				if(Longest > MaxDimension)
					ResizeImage(Image, std::max<size_t>(1, Image.m_Width * MaxDimension / Longest), std::max<size_t>(1, Image.m_Height * MaxDimension / Longest));
				m_Image = std::move(Image);
			}
		}

	public:
		CImageJob(IStorage &Storage, const SAsset &Asset, std::shared_ptr<IHttpRequest> pRequest, bool Install, bool Detail) :
			m_Storage(Storage),
			m_Asset(Asset),
			m_pRequest(std::move(pRequest)),
			m_Install(Install),
			m_Detail(Detail)
		{
			Abortable(true);
		}

		bool Abort() override
		{
			m_Cancelled = true;
			return IJob::Abort();
		}

		std::atomic<bool> m_Cancelled{false};
		EInstall m_Result = EInstall::INVALID;
		CImageInfo m_Image;
	};
}

class CAssetCatalog::CImpl
{
	enum ESort
	{
		RELEVANCE,
		NEWEST,
		POPULAR,
		NAME,
	};

	struct SView
	{
		CLineInputBuffered<120> m_Search;
		CListBox m_List;
		CScrollRegion m_SortScroll;
		CScrollRegion m_InstalledScroll;
		CUi::SDropDownState m_SortState;
		CUi::SDropDownState m_InstalledState;
		CButtonContainer m_ClearAuthor;
		int m_Sort = RELEVANCE;
		int m_InstalledFilter = 0;
		int64_t m_AuthorId = 0;
		std::string m_AuthorName;
		int m_Version = -1;
		int m_Page = 0;
		SKey m_Selected;
		std::vector<const SAsset *> m_vMatches;

		SView()
		{
			m_SortState.m_SelectionPopupContext.m_pScrollRegion = &m_SortScroll;
			m_InstalledState.m_SelectionPopupContext.m_pScrollRegion = &m_InstalledScroll;
		}
	};

	struct SInstall
	{
		SAsset m_Asset;
		EInstall m_State = EInstall::NONE;
		int m_InstalledInCycle = -1;
		std::shared_ptr<IHttpRequest> m_pRequest;
		std::shared_ptr<CImageJob> m_pJob;
	};

	struct SPreviewKey
	{
		SKey m_Key;
		bool m_Detail = false;
		auto operator<=>(const SPreviewKey &) const = default;
	};

	struct SPreview
	{
		std::string m_Url;
		std::string m_Checksum;
		IGraphics::CTextureHandle m_Texture;
		size_t m_Width = 0;
		size_t m_Height = 0;
		size_t m_Charge = 0;
		int64_t m_LastSeen = 0;
		int64_t m_ExpireFailure = 0;
	};

	std::array<std::map<int64_t, SAsset>, NUM_CATEGORIES> m_aAssets;
	std::array<SView, NUM_CATEGORIES> m_aViews;
	std::array<CButtonContainer, NUM_SOURCES> m_aSourceButtons;
	std::array<CButtonContainer, NUM_CATEGORIES> m_aCategoryButtons;
	CButtonContainer m_RefreshButton;
	CButtonContainer m_PrevPageButton;
	CButtonContainer m_NextPageButton;
	CButtonContainer m_InstallActionButton;
	CButtonContainer m_ApplyButton;
	CButtonContainer m_DownloadAddButton;
	int m_Source = SOURCE_ACLIENT;
	int m_AcTab = AC_GAME;
	int m_Tab = ENTITIES;
	CEditorMap *m_pEditorMap = nullptr;
	std::optional<SAsset> m_MapAdd;
	std::shared_ptr<CReadMapImageJob> m_pMapImageJob;
	int m_IndexVersion = 0;
	bool m_Started = false;
	std::array<bool, NUM_CATEGORIES> m_aIndexPending{};
	std::array<bool, NUM_CATEGORIES> m_aIndexAttempted{};
	std::array<bool, NUM_CATEGORIES> m_aIndexPartial{};
	int m_IndexCategory = -1;
	int m_IndexPage = 1;
	int m_IndexCycle = 0;
	bool m_IndexUseReadmeFallback = false;
	std::string m_IndexBaseUrl;
	std::map<int64_t, SAsset> m_Staged;
	std::shared_ptr<IHttpRequest> m_pIndexRequest;
	std::shared_ptr<CIndexJob> m_pIndexJob;

	std::map<SKey, SInstall> m_Installs;
	std::vector<SKey> m_vInstallQueue;
	std::shared_ptr<CCheckInstalledJob> m_pApplyJob;
	std::string m_PreviousSelection;

	int64_t m_LastRender = -time_freq();
	int64_t m_LastLikesSyncCheck = -time_freq();
	std::vector<SPreviewKey> m_vWanted;
	std::map<SPreviewKey, SPreview> m_Previews;
	SPreviewKey m_ActivePreview;
	SAsset m_ActivePreviewAsset;
	std::shared_ptr<IHttpRequest> m_pPreviewRequest;
	std::shared_ptr<CImageJob> m_pPreviewJob;
	size_t m_PreviewBytes = 0;

	int ActiveCategory(const CEditor *pEditor = nullptr) const
	{
		if(pEditor || m_pEditorMap)
			return MAPRES;
		return m_Source == SOURCE_ACLIENT ? m_AcTab : m_Tab;
	}

	SAsset *Find(SKey Key)
	{
		auto &Category = m_aAssets[Key.m_Category];
		const auto It = Category.find(Key.m_Id);
		return It == Category.end() ? nullptr : &It->second;
	}

	void RequestIndex(int Category, bool Force = false)
	{
		m_Started = true;
		if(Category != m_IndexCategory && (Force || !m_aIndexAttempted[Category]))
			m_aIndexPending[Category] = true;
	}

	void FinishCategory(bool Complete)
	{
		auto &Assets = m_aAssets[m_IndexCategory];
		if(Complete || !m_Staged.empty())
		{
			for(auto &[Id, Asset] : m_Staged)
			{
				const auto Install = m_Installs.find(Asset.m_Key);
				if(Install != m_Installs.end() && Install->second.m_State == EInstall::INSTALLED && Install->second.m_InstalledInCycle == m_IndexCycle && Install->second.m_Asset.m_Checksum == Asset.m_Checksum)
					Asset.m_Installed = true;
			}
			if(Complete)
				Assets = std::move(m_Staged);
			else
				for(auto &[Id, Asset] : m_Staged)
					Assets.insert_or_assign(Id, std::move(Asset));
			++m_IndexVersion;
		}
		m_Staged.clear();
		m_aIndexPartial[m_IndexCategory] = !Complete;
		m_IndexPage = 1;
		m_IndexUseReadmeFallback = false;
		m_IndexBaseUrl.clear();
		m_IndexCategory = -1;
	}

	void UpdateIndex(CGameClient &Game)
	{
		if(m_IndexCategory == -1)
		{
			const int PriorityCategory = ActiveCategory();
			if(m_aIndexPending[PriorityCategory])
				m_IndexCategory = PriorityCategory;
			else
			{
				const decltype(m_aIndexPending)::const_iterator Pending = std::find(m_aIndexPending.cbegin(), m_aIndexPending.cend(), true);
				if(Pending == m_aIndexPending.cend())
					return;
				m_IndexCategory = Pending - m_aIndexPending.cbegin();
			}
			m_aIndexPending[m_IndexCategory] = false;
			m_aIndexAttempted[m_IndexCategory] = true;
			m_IndexPage = 1;
			m_IndexUseReadmeFallback = false;
			m_IndexBaseUrl.clear();
			++m_IndexCycle;
		}
		if(m_pIndexRequest && m_pIndexRequest->Done())
		{
			if(HttpOk(*m_pIndexRequest))
			{
				m_pIndexJob = std::make_shared<CIndexJob>(*Game.Storage(), m_IndexCategory, m_pIndexRequest, m_IndexUseReadmeFallback, m_IndexBaseUrl);
				Game.Engine()->AddJob(m_pIndexJob);
			}
			else if(IsAClientCategory(m_IndexCategory) && !m_IndexUseReadmeFallback)
			{
				m_IndexUseReadmeFallback = true;
			}
			else
				FinishCategory(false);
			m_pIndexRequest.reset();
		}
		if(m_pIndexJob && m_pIndexJob->Done())
		{
			if(m_pIndexJob->State() != IJob::STATE_DONE || m_pIndexJob->m_Total < 0)
			{
				if(IsAClientCategory(m_IndexCategory) && !m_IndexUseReadmeFallback)
					m_IndexUseReadmeFallback = true;
				else
					FinishCategory(false);
			}
			else if(IsAClientCategory(m_IndexCategory))
			{
				for(auto &Asset : m_pIndexJob->m_vAssets)
				{
					if(Asset.m_Key.m_Category == AC_GAME)
						Asset.m_Likes = Game.m_AClientConfigSync.GetGameSkinLikes(Asset.FileName().c_str());
					m_Staged.insert_or_assign(Asset.m_Key.m_Id, std::move(Asset));
				}
				FinishCategory(true);
			}
			else
			{
				for(auto &Asset : m_pIndexJob->m_vAssets)
					m_Staged.insert_or_assign(Asset.m_Key.m_Id, std::move(Asset));
				if((m_IndexPage - 1) * CATALOG_PAGE_SIZE + m_pIndexJob->m_Count >= m_pIndexJob->m_Total)
					FinishCategory(true);
				else if(m_pIndexJob->m_Count < CATALOG_PAGE_SIZE || m_IndexPage == MAX_PAGES)
					FinishCategory(false);
				else
					++m_IndexPage;
			}
			m_pIndexJob.reset();
		}
		if(m_IndexCategory >= 0 && !m_pIndexRequest && !m_pIndexJob)
		{
			if(IsAClientCategory(m_IndexCategory))
			{
				const char *pConfigUrl = m_IndexCategory == AC_GAME ? g_Config.m_ClGameskinDownloadUrl : g_Config.m_ClEntitiesDownloadUrl;
				std::string ApiTreesUrl;
				if(!ParseGitHubRawUrl(pConfigUrl, m_IndexBaseUrl, ApiTreesUrl))
				{
					FinishCategory(false);
					return;
				}
				if(ApiTreesUrl.empty())
					m_IndexUseReadmeFallback = true;
				const std::string Url = m_IndexUseReadmeFallback ? (m_IndexBaseUrl + "README.md") : ApiTreesUrl;
				if(Url.size() > MAX_REQUEST_URL_LENGTH)
				{
					FinishCategory(false);
					return;
				}
				m_pIndexRequest = Request(*Game.Http(), Url.c_str(), MAX_INDEX_BYTES, HTTPLOG::FAILURE, m_IndexUseReadmeFallback ? nullptr : "application/vnd.github+json");
			}
			else
			{
				char aUrl[256];
				str_format(aUrl, sizeof(aUrl), "%s/api/%s/read?page=%d&limit=%d&sort=name&status=accepted", HOST, aCategories[m_IndexCategory].m_pApi, m_IndexPage, CATALOG_PAGE_SIZE);
				m_pIndexRequest = Request(*Game.Http(), aUrl, MAX_INDEX_BYTES, HTTPLOG::FAILURE);
			}
		}
	}

	bool IsInstallQueueFull() const
	{
		return m_vInstallQueue.size() >= MAX_INSTALL_QUEUE;
	}

	bool QueueInstall(const SAsset &Asset)
	{
		auto &Install = m_Installs[Asset.m_Key];
		if(Asset.m_Installed || IsInstallQueueFull() || Install.m_State == EInstall::QUEUED || Install.m_pRequest || Install.m_pJob)
			return false;
		Install.m_Asset = Asset;
		Install.m_State = EInstall::QUEUED;
		m_vInstallQueue.push_back(Asset.m_Key);
		return true;
	}

	void Cancel(SInstall &Install)
	{
		std::erase(m_vInstallQueue, Install.m_Asset.m_Key);
		if(Install.m_pRequest)
			Install.m_pRequest->Abort();
		if(Install.m_pJob)
			Install.m_pJob->m_Cancelled = true;
		Install.m_State = EInstall::CANCELLED;
		if(m_MapAdd && m_MapAdd->m_Key == Install.m_Asset.m_Key && m_MapAdd->m_Checksum == Install.m_Asset.m_Checksum)
			m_MapAdd.reset();
	}

	void UpdateInstalls(CMenus &Menus, CGameClient &Game)
	{
		int Active = 0;
		for(auto &[Key, Install] : m_Installs)
		{
			if(Install.m_pRequest && Install.m_pRequest->Done())
			{
				if(Install.m_State == EInstall::DOWNLOADING)
				{
					if(HttpOk(*Install.m_pRequest))
					{
						Install.m_pJob = std::make_shared<CImageJob>(*Game.Storage(), Install.m_Asset, Install.m_pRequest, true, false);
						Game.Engine()->AddJob(Install.m_pJob);
						Install.m_State = EInstall::VALIDATING;
					}
					else
						Install.m_State = EInstall::FAILED;
				}
				Install.m_pRequest.reset();
			}
			if(Install.m_pJob && Install.m_pJob->Done())
			{
				const bool Finished = Install.m_pJob->State() == IJob::STATE_DONE;
				if(Install.m_State != EInstall::CANCELLED || (Finished && Install.m_pJob->m_Result == EInstall::INSTALLED))
					Install.m_State = Finished ? Install.m_pJob->m_Result : EInstall::FAILED;
				Install.m_pJob.reset();
				if(Install.m_State == EInstall::INSTALLED)
				{
					Install.m_InstalledInCycle = Key.m_Category == m_IndexCategory ? m_IndexCycle : -1;
					SAsset *pAsset = Find(Key);
					if(pAsset && pAsset->m_Checksum == Install.m_Asset.m_Checksum)
					{
						pAsset->m_Installed = true;
						++m_IndexVersion;
					}
					if(Key.m_Category != MAPRES)
						Menus.RefreshCatalogAssetList(aCategories[Key.m_Category].m_pLocal);
				}
			}
			Active += Install.m_pRequest || Install.m_pJob;
		}
		while(Active < MAX_INSTALLS && !m_vInstallQueue.empty())
		{
			auto &Install = m_Installs.at(m_vInstallQueue.front());
			m_vInstallQueue.erase(m_vInstallQueue.begin());
			Install.m_State = EInstall::DOWNLOADING;
			Install.m_pRequest = Request(*Game.Http(), Install.m_Asset.m_FileUrl.c_str(), MAX_ASSET_BYTES);
			++Active;
		}
	}

	static const std::string &PreviewUrl(const SAsset &Asset, bool Detail)
	{
		return Detail ? Asset.m_FileUrl : Asset.m_ThumbUrl;
	}

	void RetirePreview(IGraphics &Graphics, const SPreviewKey &Key)
	{
		auto It = m_Previews.find(Key);
		if(It == m_Previews.end())
			return;
		if(It->second.m_Texture.IsValid() && !It->second.m_Texture.IsNullTexture())
			Graphics.UnloadTexture(&It->second.m_Texture);
		m_PreviewBytes -= It->second.m_Charge;
		m_Previews.erase(It);
	}

	bool IsPreviewWanted(int64_t Now)
	{
		const auto *pAsset = Find(m_ActivePreview.m_Key);
		return pAsset && pAsset->m_Checksum == m_ActivePreviewAsset.m_Checksum &&
		       PreviewUrl(*pAsset, m_ActivePreview.m_Detail) == PreviewUrl(m_ActivePreviewAsset, m_ActivePreview.m_Detail) &&
		       Now - m_LastRender < time_freq() / 4 &&
		       std::find(m_vWanted.begin(), m_vWanted.end(), m_ActivePreview) != m_vWanted.end();
	}

	void SavePreview(IGraphics &Graphics, CImageInfo *pImage, int64_t Now)
	{
		constexpr size_t MaxTextureBytes = 96 * 1024 * 1024;
		const size_t Charge = pImage ? pImage->DataSize() * 2 : 0;
		RetirePreview(Graphics, m_ActivePreview);
		while(!m_Previews.empty() && (m_Previews.size() >= MAX_PREVIEWS || m_PreviewBytes + Charge > MaxTextureBytes))
		{
			auto Oldest = m_Previews.end();
			for(auto It = m_Previews.begin(); It != m_Previews.end(); ++It)
			{
				if(std::find(m_vWanted.begin(), m_vWanted.end(), It->first) != m_vWanted.end())
					continue;
				if(Oldest == m_Previews.end() || It->second.m_LastSeen < Oldest->second.m_LastSeen)
					Oldest = It;
			}
			if(Oldest == m_Previews.end())
				break;
			RetirePreview(Graphics, Oldest->first);
		}
		auto &Preview = m_Previews[m_ActivePreview];
		Preview.m_Url = PreviewUrl(m_ActivePreviewAsset, m_ActivePreview.m_Detail);
		Preview.m_Checksum = m_ActivePreviewAsset.m_Checksum;
		Preview.m_LastSeen = Now;
		Preview.m_ExpireFailure = Now + PREVIEW_RETRY_DELAY;
		if(pImage)
		{
			Preview.m_Width = pImage->m_Width;
			Preview.m_Height = pImage->m_Height;
			Preview.m_Texture = Graphics.LoadTextureRawMove(*pImage, 0, "TeeData preview");
			Preview.m_Charge = Charge;
			m_PreviewBytes += Charge;
		}
	}

	void UpdatePreviews(CGameClient &Game, int64_t Now)
	{
		if(m_pPreviewRequest && !m_pPreviewRequest->Done() && !m_pPreviewRequest->IsAbortRequested() && !IsPreviewWanted(Now))
			m_pPreviewRequest->Abort();
		if(m_pPreviewRequest && m_pPreviewRequest->Done())
		{
			if(IsPreviewWanted(Now))
			{
				if(HttpOk(*m_pPreviewRequest))
				{
					m_pPreviewJob = std::make_shared<CImageJob>(*Game.Storage(), m_ActivePreviewAsset, m_pPreviewRequest, false, m_ActivePreview.m_Detail);
					Game.Engine()->AddJob(m_pPreviewJob);
				}
				else if(m_pPreviewRequest->State() != EHttpState::ABORTED && !m_pPreviewRequest->IsAbortRequested())
					SavePreview(*Game.Graphics(), nullptr, Now);
			}
			m_pPreviewRequest.reset();
		}
		if(m_pPreviewJob && m_pPreviewJob->Done())
		{
			if(IsPreviewWanted(Now))
			{
				auto *pImage = m_pPreviewJob->State() == IJob::STATE_DONE && m_pPreviewJob->m_Image.m_pData ? &m_pPreviewJob->m_Image : nullptr;
				SavePreview(*Game.Graphics(), pImage, Now);
			}
			m_pPreviewJob.reset();
		}
		if(m_pPreviewJob || m_pPreviewRequest || Now - m_LastRender >= time_freq() / 4)
			return;
		for(const SPreviewKey &Wanted : m_vWanted)
		{
			const auto *pAsset = Find(Wanted.m_Key);
			if(!pAsset)
				continue;
			const auto &Url = PreviewUrl(*pAsset, Wanted.m_Detail);
			const auto It = m_Previews.find(Wanted);
			if(Url.empty() || (It != m_Previews.end() && It->second.m_Url == Url && It->second.m_Checksum == pAsset->m_Checksum &&
						  ((It->second.m_Texture.IsValid() && !It->second.m_Texture.IsNullTexture()) || Now < It->second.m_ExpireFailure)))
				continue;
			m_ActivePreview = Wanted;
			m_ActivePreviewAsset = *pAsset;
			const int MaxPreviewBytes = (Wanted.m_Detail || IsAClientCategory(pAsset->m_Key.m_Category)) ? MAX_ASSET_BYTES : MAX_THUMB_BYTES;
			m_pPreviewRequest = Request(*Game.Http(), Url.c_str(), MaxPreviewBytes);
			break;
		}
	}

	static void ResetResults(SView &State)
	{
		State.m_Version = -1;
		State.m_Page = 0;
		State.m_Selected = {};
		State.m_List.Reset();
	}

	void SyncAClientGameLikes(CGameClient &Game)
	{
		bool Changed = false;
		for(auto &[Id, Asset] : m_aAssets[AC_GAME])
		{
			const int Likes = Game.m_AClientConfigSync.GetGameSkinLikes(Asset.FileName().c_str());
			if(Asset.m_Likes != Likes)
			{
				Asset.m_Likes = Likes;
				Changed = true;
			}
		}
		if(Changed)
			++m_IndexVersion;
	}

	void Rebuild(SView &State, int Category, CGameClient *pGame)
	{
		if(Category == AC_GAME && pGame)
		{
			for(auto &[Id, Asset] : m_aAssets[AC_GAME])
				Asset.m_Likes = pGame->m_AClientConfigSync.GetGameSkinLikes(Asset.FileName().c_str());
		}
		const std::string Query = Normalize(State.m_Search.GetString());
		const auto vQuery = Tokens(Query);
		std::vector<std::pair<const SAsset *, int>> vRanked;
		for(const auto &[Id, Asset] : m_aAssets[Category])
		{
			if((State.m_InstalledFilter == 1 && !Asset.m_Installed) || (State.m_InstalledFilter == 2 && Asset.m_Installed) || (State.m_AuthorId && State.m_AuthorId != Asset.m_AuthorId))
				continue;
			const int Rank = Score(Asset, Query, vQuery);
			if(Rank >= 0)
				vRanked.emplace_back(&Asset, Rank);
		}
		std::sort(vRanked.begin(), vRanked.end(), [&](const auto &A, const auto &B) {
			if(State.m_Sort == RELEVANCE && A.second != B.second)
				return A.second > B.second;
			if(State.m_Sort == NEWEST && A.first->m_Created != B.first->m_Created)
				return A.first->m_Created > B.first->m_Created;
			const int64_t PopA = Category == AC_GAME ? A.first->m_Likes : A.first->m_Downloads;
			const int64_t PopB = Category == AC_GAME ? B.first->m_Likes : B.first->m_Downloads;
			if(State.m_Sort == POPULAR && PopA != PopB)
				return PopA > PopB;
			if(A.first->m_SearchName != B.first->m_SearchName)
				return A.first->m_SearchName < B.first->m_SearchName;
			return A.first->m_Key < B.first->m_Key;
		});
		State.m_vMatches.clear();
		for(const auto &Entry : vRanked)
			State.m_vMatches.push_back(Entry.first);
		State.m_Version = m_IndexVersion;
	}

	const SPreview *Preview(const SAsset &Asset, bool Detail, int64_t Now)
	{
		const SPreviewKey Key{Asset.m_Key, Detail};
		if(std::find(m_vWanted.begin(), m_vWanted.end(), Key) == m_vWanted.end())
			m_vWanted.push_back(Key);
		const auto It = m_Previews.find(Key);
		if(It == m_Previews.end() || It->second.m_Url != PreviewUrl(Asset, Detail) || It->second.m_Checksum != Asset.m_Checksum || !It->second.m_Texture.IsValid() || It->second.m_Texture.IsNullTexture())
			return nullptr;
		It->second.m_LastSeen = Now;
		return &It->second;
	}

	void DrawTexture(IGraphics &Graphics, const SPreview &Preview, CUIRect Rect)
	{
		const float Scale = std::min(Rect.w / Preview.m_Width, Rect.h / Preview.m_Height);
		const float Width = Preview.m_Width * Scale;
		const float Height = Preview.m_Height * Scale;
		Graphics.TextureSet(Preview.m_Texture);
		Graphics.QuadsBegin();
		Graphics.SetColor(1, 1, 1, 1);
		const IGraphics::CQuadItem Quad(Rect.x + (Rect.w - Width) * 0.5f, Rect.y + (Rect.h - Height) * 0.5f, Width, Height);
		Graphics.QuadsDrawTL(&Quad, 1);
		Graphics.QuadsEnd();
	}

	static const char *CurrentSelection(int Category)
	{
		const char *apConfig[] = {g_Config.m_ClAssetGame, g_Config.m_ClAssetEmoticons, g_Config.m_ClAssetParticles, g_Config.m_ClAssetsEntities};
		const int Base = BaseCategory(Category);
		return Base >= 0 && Base < 4 ? apConfig[Base] : "";
	}

	static bool IsConfigured(const SAsset &Asset)
	{
		return Asset.FileName() == CurrentSelection(Asset.m_Key.m_Category);
	}

	void RequestApply(CGameClient &Game, const SAsset &Asset)
	{
		if(m_pApplyJob || !Asset.m_Installed)
			return;
		m_PreviousSelection = CurrentSelection(Asset.m_Key.m_Category);
		m_pApplyJob = std::make_shared<CCheckInstalledJob>(*Game.Storage(), Asset);
		Game.Engine()->AddJob(m_pApplyJob);
	}

	bool ApplySelection(CGameClient &Game, int Category, const std::string &Name)
	{
		const int Base = BaseCategory(Category);
		switch(Base)
		{
		case GAME:
			str_copy(g_Config.m_ClAssetGame, Name.c_str());
			Game.LoadGameSkin(g_Config.m_ClAssetGame);
			if(Game.m_GameSkinLoaded)
				Game.m_AClientGameSkins.RefreshPresence(true);
			return Game.m_GameSkinLoaded;
		case EMOTICONS:
			str_copy(g_Config.m_ClAssetEmoticons, Name.c_str());
			Game.LoadEmoticonsSkin(g_Config.m_ClAssetEmoticons);
			return Game.m_EmoticonsSkinLoaded;
		case PARTICLES:
			str_copy(g_Config.m_ClAssetParticles, Name.c_str());
			Game.LoadParticlesSkin(g_Config.m_ClAssetParticles);
			return Game.m_ParticlesSkinLoaded;
		case ENTITIES:
			str_copy(g_Config.m_ClAssetsEntities, Name.c_str());
			Game.m_MapImages.ChangeEntitiesPath(g_Config.m_ClAssetsEntities);
			Game.m_AClientGameSkins.RefreshPresence(true);
			return true;
		}
		return false;
	}

	void UpdateApply(CGameClient &Game)
	{
		if(!m_pApplyJob || !m_pApplyJob->Done())
			return;
		SAsset *pAsset = Find(m_pApplyJob->m_Asset.m_Key);
		if(pAsset && pAsset->m_Checksum == m_pApplyJob->m_Asset.m_Checksum && m_pApplyJob->State() == IJob::STATE_DONE)
		{
			const int Category = pAsset->m_Key.m_Category;
			if(!m_pApplyJob->m_Valid || !CheckInstalled(*Game.Storage(), *pAsset))
			{
				pAsset->m_Installed = false;
				auto &Install = m_Installs[pAsset->m_Key];
				Install.m_Asset = *pAsset;
				Install.m_State = EInstall::CONFLICT;
				++m_IndexVersion;
			}
			else if(m_PreviousSelection == CurrentSelection(Category))
			{
				if(!ApplySelection(Game, Category, pAsset->FileName()) || !CheckInstalled(*Game.Storage(), *pAsset))
				{
					ApplySelection(Game, Category, m_PreviousSelection);
					Game.Echo(TCLocalize("Could not apply this asset"));
				}
			}
		}
		m_pApplyJob.reset();
	}

	static const char *StatusLabel(EInstall State)
	{
		switch(State)
		{
		case EInstall::QUEUED:
			return TCLocalize("Queued");
		case EInstall::DOWNLOADING:
			return TCLocalize("Downloading");
		case EInstall::VALIDATING:
			return TCLocalize("Checking file");
		case EInstall::INSTALLED:
			return TCLocalize("Installed");
		case EInstall::CANCELLED:
			return TCLocalize("Cancelled");
		case EInstall::FAILED:
			return TCLocalize("Download failed");
		case EInstall::INVALID:
			return TCLocalize("Invalid or incompatible PNG");
		case EInstall::CONFLICT:
			return TCLocalize("A local file already uses this name");
		default:
			return "";
		}
	}

	void Label(CUi &Ui, const CUIRect &Rect, const char *pText, float Size, ETextAlignment Align = TEXTALIGN_ML)
	{
		SLabelProperties Props;
		Props.m_MaxWidth = Rect.w;
		Props.m_StopAtEnd = true;
		Props.m_EllipsisAtEnd = true;
		Ui.DoLabel(&Rect, pText, Size, Align, Props);
	}

	struct SRenderContext
	{
		CMenus *m_pMenus;
		CEditor *m_pEditor;

		CUi &Ui() const { return *(m_pEditor ? m_pEditor->Ui() : m_pMenus->Ui()); }
		IGraphics &Graphics() const { return *(m_pEditor ? m_pEditor->Graphics() : m_pMenus->Graphics()); }

		bool Button(CButtonContainer &Id, const char *pLabel, int Checked, const CUIRect &Rect) const
		{
			return m_pEditor ? m_pEditor->DoButton_Ex(&Id, pLabel, Checked, &Rect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 10.0f) :
					   m_pMenus->DoButton_Menu(&Id, pLabel, Checked, &Rect);
		}
	};

	void RenderDetails(const SRenderContext &Context, const SAsset &Asset, CUIRect Box, int64_t Now)
	{
		CUi &Ui = Context.Ui();
		IGraphics &Graphics = Context.Graphics();
		Box.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.21f), IGraphics::CORNER_ALL, 7.0f);
		Box.Margin(9.0f, &Box);
		CUIRect Row;
		Box.HSplitTop(22.0f, &Row, &Box);
		Label(Ui, Row, Asset.m_Name.c_str(), 16.0f);
		Box.HSplitTop(5.0f, nullptr, &Box);
		Box.HSplitBottom(22.0f, &Box, &Row);
		const bool MapAsset = Context.m_pEditor != nullptr;
		const bool Adding = MapAsset && m_MapAdd && m_MapAdd->m_Key == Asset.m_Key && m_MapAdd->m_Checksum == Asset.m_Checksum;
		const bool InMap = MapAsset && std::any_of(Context.m_pEditor->Map()->m_vpImages.begin(), Context.m_pEditor->Map()->m_vpImages.end(), [&](const auto &pImage) {
			return Asset.FileName() == pImage->m_aName;
		});
		CUIRect InstallButton = Row;
		if(Asset.m_Installed)
		{
			if(MapAsset)
			{
				if(!InMap && !m_MapAdd && !m_pMapImageJob && Context.Button(m_ApplyButton, Localize("Add"), 0, Row))
					m_MapAdd = Asset;
			}
			else
			{
				const bool Applying = m_pApplyJob && m_pApplyJob->m_Asset.m_Key == Asset.m_Key;
				if(!IsConfigured(Asset) && Context.Button(m_ApplyButton, Applying ? TCLocalize("Checking file") : TCLocalize("Apply"), 0, Row) && !m_pApplyJob)
					RequestApply(*Context.m_pMenus->GameClient(), Asset);
			}
		}
		const auto It = m_Installs.find(Asset.m_Key);
		const EInstall Transfer = It == m_Installs.end() || It->second.m_Asset.m_Checksum != Asset.m_Checksum ? EInstall::NONE : It->second.m_State;
		const EInstall Status = Asset.m_Installed ? EInstall::INSTALLED : Transfer;
		const bool Cancelable = Transfer == EInstall::QUEUED || Transfer == EInstall::VALIDATING || Transfer == EInstall::DOWNLOADING;
		if(!Asset.m_Installed && !Cancelable && IsInstallQueueFull())
			Label(Ui, Row, TCLocalize("Download queue full"), 11.0f, TEXTALIGN_MC);
		else if(!Asset.m_Installed)
		{
			const char *pAction = Cancelable                 ? TCLocalize("Cancel") :
					      Transfer == EInstall::NONE ? (MapAsset ? Localize("Download") : TCLocalize("Install")) :
									   TCLocalize("Retry");
			if(MapAsset && !Cancelable && !InMap && !m_MapAdd && !m_pMapImageJob)
			{
				CUIRect DownloadAddButton;
				const char *pAdd = TCLocalize("Download & Add");
				const float DownloadWidth = Row.w * 0.44f;
				ITextRender &Text = *Context.m_pEditor->TextRender();
				if(DownloadWidth < Text.TextWidth(10.0f, pAction) + 4.0f || Row.w - DownloadWidth < Text.TextWidth(10.0f, pAdd) + 8.0f)
				{
					DownloadAddButton = Row;
					Box.HSplitBottom(3.0f, &Box, nullptr);
					Box.HSplitBottom(22.0f, &Box, &InstallButton);
				}
				else
				{
					InstallButton.VSplitLeft(DownloadWidth, &InstallButton, &DownloadAddButton);
					DownloadAddButton.VSplitLeft(4.0f, nullptr, &DownloadAddButton);
				}
				if(Context.Button(m_DownloadAddButton, pAdd, 0, DownloadAddButton) && QueueInstall(Asset))
					m_MapAdd = Asset;
			}
			if(Context.Button(m_InstallActionButton, pAction, 0, InstallButton))
			{
				if(Cancelable)
					Cancel(It->second);
				else
					QueueInstall(Asset);
			}
		}
		Box.HSplitBottom(21.0f, &Box, &Row);
		char aStatus[160];
		if(Status == EInstall::DOWNLOADING && It->second.m_pRequest)
			str_format(aStatus, sizeof(aStatus), "%s %d%%", StatusLabel(Status), std::clamp(It->second.m_pRequest->Progress(), 0, 100));
		else
			str_copy(aStatus, InMap                                                 ? TCLocalize("In map") :
					  Adding && Asset.m_Installed                           ? TCLocalize("Checking file") :
					  !MapAsset && Asset.m_Installed && IsConfigured(Asset) ? TCLocalize("Applied") :
												  StatusLabel(Status));
		Label(Ui, Row, aStatus, 11.0f, TEXTALIGN_MC);
		if(IsAClientCategory(Asset.m_Key.m_Category) && Box.h > 42.0f)
		{
			CUIRect Meta;
			Box.HSplitTop(14.0f, &Meta, &Box);
			Box.HSplitTop(3.0f, nullptr, &Box);
			char aMeta[96];
			if(Asset.m_Key.m_Category == AC_GAME && Asset.m_Size > 0)
			{
				char aLikes[48];
				str_format(aLikes, sizeof(aLikes), TCLocalize("Likes: %d"), Asset.m_Likes);
				str_format(aMeta, sizeof(aMeta), "%s · %.0f KB", aLikes, Asset.m_Size / 1024.0f);
			}
			else if(Asset.m_Key.m_Category == AC_GAME)
				str_format(aMeta, sizeof(aMeta), TCLocalize("Likes: %d"), Asset.m_Likes);
			else if(Asset.m_Size > 0)
				str_format(aMeta, sizeof(aMeta), "AClient DB · %.0f KB", Asset.m_Size / 1024.0f);
			else
				str_copy(aMeta, "AClient DB");
			Label(Ui, Meta, aMeta, 10.0f);
		}
		if(Box.h <= 16.0f)
			return;
		const auto *pDetail = Preview(Asset, !IsAClientCategory(Asset.m_Key.m_Category), Now);
		const int Base = BaseCategory(Asset.m_Key.m_Category);
		if(Base == GAME)
		{
			if(pDetail)
				BestClientBetterPreview::RenderGunpack(&Graphics, pDetail->m_Texture, Box);
		}
		else if(Base == ENTITIES)
		{
			if(pDetail)
				BestClientBetterPreview::RenderEntities(&Graphics, pDetail->m_Texture, Box, Box.w);
		}
		else if(const auto *pImage = pDetail ? pDetail : Preview(Asset, false, Now))
			DrawTexture(Graphics, *pImage, Box);
	}

public:
	void Render(const SRenderContext &Context, CUIRect View)
	{
		const int64_t Now = time_get();
		m_LastRender = Now;
		m_vWanted.clear();
		CUi &Ui = Context.Ui();
		CUIRect Sources, Categories, Controls, Status, Button;
		if(!Context.m_pEditor)
		{
			View.HSplitTop(8.0f, nullptr, &View);
			View.HSplitTop(20.0f, &Sources, &View);
			static constexpr std::array<const char *, NUM_SOURCES> aSourceLabels = {"AClient DB", "TeeData"};
			for(size_t i = 0; i < NUM_SOURCES; ++i)
			{
				Sources.VSplitLeft(Sources.w / (NUM_SOURCES - i), &Button, &Sources);
				const int Corners = i == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R;
				if(Context.m_pMenus->DoButton_MenuTab(&m_aSourceButtons[i], aSourceLabels[i], m_Source == static_cast<int>(i), &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
					m_Source = static_cast<int>(i);
			}
			View.HSplitTop(4.0f, nullptr, &View);
			View.HSplitTop(20.0f, &Categories, &View);
			if(m_Source == SOURCE_ACLIENT)
			{
				constexpr int aAcOrder[] = {AC_GAME, AC_ENTITIES};
				for(size_t i = 0; i < std::size(aAcOrder); ++i)
				{
					const int TabCategory = aAcOrder[i];
					Categories.VSplitLeft(Categories.w / (std::size(aAcOrder) - i), &Button, &Categories);
					const int Corners = i == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R;
					if(Context.m_pMenus->DoButton_MenuTab(&m_aCategoryButtons[TabCategory], TCLocalize(aCategories[TabCategory].m_pLabel), m_AcTab == TabCategory, &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
						m_AcTab = TabCategory;
				}
			}
			else
			{
				constexpr int aOrder[] = {ENTITIES, GAME, EMOTICONS, PARTICLES};
				for(size_t i = 0; i < std::size(aOrder); ++i)
				{
					const int TabCategory = aOrder[i];
					Categories.VSplitLeft(Categories.w / (std::size(aOrder) - i), &Button, &Categories);
					const int Corners = i == 0 ? IGraphics::CORNER_L : i == std::size(aOrder) - 1 ? IGraphics::CORNER_R :
															IGraphics::CORNER_NONE;
					if(Context.m_pMenus->DoButton_MenuTab(&m_aCategoryButtons[TabCategory], TCLocalize(aCategories[TabCategory].m_pLabel), m_Tab == TabCategory, &Button, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
						m_Tab = TabCategory;
				}
			}
		}

		const int Category = ActiveCategory(Context.m_pEditor);
		RequestIndex(Category);
		if(Category == AC_GAME && Context.m_pMenus)
		{
			Context.m_pMenus->GameClient()->m_AClientConfigSync.RefreshGameSkinLikes(false);
			if(Now - m_LastLikesSyncCheck >= time_freq())
			{
				m_LastLikesSyncCheck = Now;
				SyncAClientGameLikes(*Context.m_pMenus->GameClient());
			}
		}
		SView &State = m_aViews[Category];
		View.HSplitTop(6.0f, nullptr, &View);
		View.HSplitTop(20.0f, &Controls, &View);
		Controls.VSplitRight(std::min(78.0f, View.w * 0.16f), &Controls, &Button);
		if(Context.Button(m_RefreshButton, TCLocalize("Refresh"), 0, Button))
		{
			RequestIndex(Category, true);
			if(Category == AC_GAME && Context.m_pMenus)
				Context.m_pMenus->GameClient()->m_AClientConfigSync.RefreshGameSkinLikes(true);
		}
		Controls.VSplitRight(4.0f, &Controls, nullptr);
		Controls.VSplitRight(std::min(102.0f, View.w * 0.20f), &Controls, &Button);
		const char *apInstalled[] = {TCLocalize("All"), TCLocalize("Installed"), TCLocalize("Not installed")};
		const int InstalledFilter = Ui.DoDropDown(&Button, State.m_InstalledFilter, apInstalled, std::size(apInstalled), State.m_InstalledState);
		if(InstalledFilter != State.m_InstalledFilter)
		{
			State.m_InstalledFilter = InstalledFilter;
			ResetResults(State);
		}
		Controls.VSplitRight(4.0f, &Controls, nullptr);
		Controls.VSplitRight(std::min(106.0f, View.w * 0.22f), &Controls, &Button);
		const char *apSort[] = {TCLocalize("Relevance"), TCLocalize("Newest"), TCLocalize("Popular"), TCLocalize("Name A-Z")};
		const int Sort = Ui.DoDropDown(&Button, State.m_Sort, apSort, std::size(apSort), State.m_SortState);
		if(Sort != State.m_Sort)
		{
			State.m_Sort = Sort;
			ResetResults(State);
		}
		Controls.VSplitRight(4.0f, &Controls, nullptr);
		if(Ui.DoEditBox_Search(&State.m_Search, &Controls, 13.0f, !Ui.IsPopupOpen()))
		{
			ResetResults(State);
		}
		if(State.m_AuthorId)
		{
			View.HSplitTop(4.0f, nullptr, &View);
			View.HSplitTop(17.0f, &Button, &View);
			Button.VSplitLeft(std::min(200.0f, Button.w), &Button, nullptr);
			char aLabel[160];
			str_format(aLabel, sizeof(aLabel), "%s: %s ×", TCLocalize("Author"), State.m_AuthorName.c_str());
			if(Context.Button(State.m_ClearAuthor, aLabel, 1, Button))
			{
				State.m_AuthorId = 0;
				State.m_AuthorName.clear();
				ResetResults(State);
			}
		}

		if(State.m_Version != m_IndexVersion)
			Rebuild(State, Category, Context.m_pMenus ? Context.m_pMenus->GameClient() : nullptr);
		View.HSplitTop(21.0f, &Status, &View);
		View.HSplitBottom(5.0f, &View, nullptr);
		const bool IsLoading = m_IndexCategory == Category || m_aIndexPending[Category];
		const bool IsPartial = m_aIndexPartial[Category];
		const char *pSourceName = IsAClientCategory(Category) ? "AClient DB" : "TeeData";
		char aStatus[220];
		str_format(aStatus, sizeof(aStatus), "%s · %d%s%s", pSourceName, static_cast<int>(State.m_vMatches.size()),
			IsLoading ? " · " : IsPartial ? " · " :
							"",
			IsLoading ? TCLocalize("Loading catalog") : IsPartial ? TCLocalize("Catalog incomplete. Try Refresh.") :
										"");
		Label(Ui, Status, aStatus, 11.0f);

		if(State.m_vMatches.empty())
		{
			const char *pEmpty = IsLoading ? TCLocalize("Loading catalog") :
					     IsPartial ? TCLocalize("Catalog incomplete. Try Refresh.") :
							 TCLocalize("No assets found");
			Label(Ui, View, pEmpty, 16.0f, TEXTALIGN_MC);
			return;
		}
		const int Results = State.m_vMatches.size();
		const int Pages = (Results + RESULTS_PER_PAGE - 1) / RESULTS_PER_PAGE;
		const int PreviousPage = State.m_Page;
		State.m_Page = std::clamp(State.m_Page, 0, Pages - 1);
		if(Pages > 1)
		{
			CUIRect Footer, Previous, Next;
			View.HSplitBottom(20.0f, &View, &Footer);
			View.HSplitBottom(4.0f, &View, nullptr);
			constexpr float ButtonWidth = 85.0f;
			constexpr float LabelWidth = 80.0f;
			constexpr float Gap = 5.0f;
			constexpr float PagerWidth = 2.0f * (ButtonWidth + Gap) + LabelWidth;
			Footer.VMargin(std::max(0.0f, (Footer.w - PagerWidth) / 2.0f), &Footer);
			const float Scale = Footer.w / PagerWidth;
			Footer.VSplitLeft(ButtonWidth * Scale, &Previous, &Footer);
			Footer.VSplitRight(ButtonWidth * Scale, &Footer, &Next);
			Footer.VMargin(Gap * Scale, &Footer);
			if(State.m_Page > 0 && Context.Button(m_PrevPageButton, TCLocalize("Previous page"), 0, Previous))
				--State.m_Page;
			if(State.m_Page + 1 < Pages && Context.Button(m_NextPageButton, TCLocalize("Next page"), 0, Next))
				++State.m_Page;
			char aPageLabel[80];
			str_format(aPageLabel, sizeof(aPageLabel), TCLocalize("Page %d / %d"), State.m_Page + 1, Pages);
			Label(Ui, Footer, aPageLabel, 11.0f, TEXTALIGN_MC);
		}
		if(State.m_Page != PreviousPage)
		{
			State.m_Selected = {};
			State.m_List.Reset();
		}
		const int PageStart = State.m_Page * RESULTS_PER_PAGE;
		const int PageSize = std::min(RESULTS_PER_PAGE, Results - PageStart);
		int Selected = 0;
		for(int i = 0; i < PageSize; ++i)
			if(State.m_vMatches[PageStart + i]->m_Key == State.m_Selected)
			{
				Selected = i;
				break;
			}

		CUIRect Grid, Details;
		View.VSplitRight(std::clamp(View.w * 0.31f, 142.0f, 260.0f), &Grid, &Details);
		Grid.VSplitRight(7.0f, &Grid, nullptr);
		RenderDetails(Context, *State.m_vMatches[PageStart + Selected], Details, Now);
		State.m_List.SetActive(!Ui.IsPopupOpen() && CLineInput::GetActiveInput() != &State.m_Search);
		State.m_List.DoStart(79.0f, PageSize, std::clamp(static_cast<int>(Grid.w / 122.0f), 1, 8), 1, Selected, &Grid, false);
		bool AuthorChanged = false;
		for(int i = 0; i < PageSize; ++i)
		{
			const SAsset *pAsset = State.m_vMatches[PageStart + i];
			const auto Item = State.m_List.DoNextItem(pAsset);
			if(!Item.m_Visible)
				continue;
			CUIRect Card, Title, Author;
			Item.m_Rect.Margin(3.0f, &Card);
			Card.Draw(ColorRGBA(0.04f, 0.06f, 0.09f, 0.68f), IGraphics::CORNER_ALL, 5.0f);
			Card.Margin(4.0f, &Card);
			Card.HSplitBottom(13.0f, &Card, &Author);
			Card.HSplitBottom(15.0f, &Card, &Title);
			const auto *pImage = Preview(*pAsset, false, Now);
			if(pImage)
			{
				if(Category == AC_ENTITIES)
					BestClientBetterPreview::RenderEntities(&Context.Graphics(), pImage->m_Texture, Card, Card.w);
				else
					DrawTexture(Context.Graphics(), *pImage, Card);
			}
			else
				Label(Ui, Card, TCLocalize(Category == MAPRES ? "Map image" : aCategories[Category].m_pLabel), 10.0f, TEXTALIGN_MC);
			Label(Ui, Title, pAsset->m_Name.c_str(), 11.5f, TEXTALIGN_MC);
			const auto Install = m_Installs.find(pAsset->m_Key);
			const bool HasTransfer = Install != m_Installs.end() && Install->second.m_Asset.m_Checksum == pAsset->m_Checksum &&
						 (Install->second.m_pRequest || Install->second.m_pJob || Install->second.m_State == EInstall::QUEUED);
			if(pAsset->m_Installed || HasTransfer)
			{
				CUIRect Badge;
				Card.HSplitTop(12.0f, &Badge, nullptr);
				Badge.VSplitRight(std::min(78.0f, Badge.w), nullptr, &Badge);
				Badge.Draw(ColorRGBA(0.02f, 0.02f, 0.02f, 0.8f), IGraphics::CORNER_ALL, 3.0f);
				Badge.VMargin(3.0f, &Badge);
				const char *pBadge = HasTransfer ? StatusLabel(Install->second.m_State) :
						     (!Context.m_pEditor && IsConfigured(*pAsset)) ? TCLocalize("Applied") :
												     TCLocalize("Installed");
				Label(Ui, Badge, pBadge, 8.0f, TEXTALIGN_MC);
			}
			if(IsAClientCategory(Category))
			{
				char aFooter[64];
				if(Category == AC_GAME)
					str_format(aFooter, sizeof(aFooter), TCLocalize("Likes: %d"), pAsset->m_Likes);
				else if(pAsset->m_Size > 0)
					str_format(aFooter, sizeof(aFooter), "%.0f KB", pAsset->m_Size / 1024.0f);
				else
					str_copy(aFooter, "AClient DB");
				Label(Ui, Author, aFooter, 9.0f, TEXTALIGN_MC);
			}
			else
			{
				const bool HasAuthor = pAsset->m_AuthorId > 0 && !pAsset->m_Author.empty();
				if(HasAuthor && Ui.DoButtonLogic(&pAsset->m_Author, 0, &Author, BUTTONFLAG_LEFT))
				{
					State.m_AuthorId = pAsset->m_AuthorId;
					State.m_AuthorName = pAsset->m_Author;
					State.m_Search.Clear();
					AuthorChanged = true;
				}
				if(HasAuthor && Ui.HotItem() == &pAsset->m_Author)
					Author.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.13f), IGraphics::CORNER_ALL, 3.0f);
				Label(Ui, Author, HasAuthor ? pAsset->m_Author.c_str() : TCLocalize("Unknown author"), 9.0f, TEXTALIGN_MC);
			}
		}
		const int NewSelected = State.m_List.DoEnd();
		if(AuthorChanged)
			ResetResults(State);
		else if(NewSelected >= 0 && NewSelected < PageSize)
			State.m_Selected = State.m_vMatches[PageStart + NewSelected]->m_Key;
	}

	bool IsMapEditorOpen(const CEditor &Editor) const
	{
		return m_pEditorMap && m_pEditorMap == Editor.Map();
	}

	void OpenMapEditor(CEditor &Editor)
	{
		if(m_pEditorMap || Editor.m_Dialog != DIALOG_NONE)
			return;
		if(auto *pInput = CLineInput::GetActiveInput())
			pInput->Deactivate();
		Editor.Ui()->ClosePopupMenus();
		Editor.Ui()->SetActiveItem(nullptr);
		m_pEditorMap = Editor.Map();
		Editor.m_Dialog = DIALOG_MAP_ASSET_CATALOG;
	}

	void CloseMapEditor(CEditor &Editor)
	{
		if(Editor.m_Dialog == DIALOG_MAP_ASSET_CATALOG)
			Editor.m_Dialog = DIALOG_NONE;
		if(!m_pEditorMap)
			return;
		m_pEditorMap = nullptr;
		m_MapAdd.reset();
		m_vWanted.clear();
		m_LastRender = -time_freq();
		if(m_pMapImageJob)
			m_pMapImageJob->Abort();
		SView &State = m_aViews[MAPRES];
		if(CLineInput::GetActiveInput() == &State.m_Search)
			State.m_Search.Deactivate();
		Editor.Ui()->ClosePopupMenu(&State.m_SortState.m_SelectionPopupContext);
		Editor.Ui()->ClosePopupMenu(&State.m_InstalledState.m_SelectionPopupContext);
		Editor.Ui()->SetActiveItem(nullptr);
		Editor.Ui()->SetHotItem(nullptr);
		Editor.Ui()->SetHotScrollRegion(nullptr);
	}

	void FinishMapEditor(CEditor &Editor, bool Active)
	{
		if(!Active || !IsMapEditorOpen(Editor))
		{
			CloseMapEditor(Editor);
			return;
		}
		if(!m_MapAdd || Editor.Ui()->IsPopupOpen())
			return;

		const SAsset Asset = *m_MapAdd;
		auto *pAsset = Find(Asset.m_Key);
		if(m_pMapImageJob)
		{
			if(!m_pMapImageJob->Done())
				return;
			const bool Valid = m_pMapImageJob->State() == IJob::STATE_DONE && m_pMapImageJob->m_Image.m_pData;
			if(Valid && pAsset && pAsset->m_Checksum == Asset.m_Checksum)
				Editor.AddCatalogImage(Asset.FileName().c_str(), std::move(m_pMapImageJob->m_Image));
			else
			{
				if(!Valid && pAsset && pAsset->m_Checksum == Asset.m_Checksum)
				{
					pAsset->m_Installed = false;
					auto &Install = m_Installs[pAsset->m_Key];
					Install.m_Asset = *pAsset;
					Install.m_State = EInstall::CONFLICT;
					++m_IndexVersion;
				}
				Editor.ShowFileDialogError("%s", TCLocalize("Could not add this image"));
			}
			m_MapAdd.reset();
			m_pMapImageJob.reset();
		}
		else
		{
			auto Install = m_Installs.find(Asset.m_Key);
			const bool Installed = pAsset && pAsset->m_Checksum == Asset.m_Checksum && pAsset->m_Installed;
			if(Installed)
			{
				m_pMapImageJob = std::make_shared<CReadMapImageJob>(*Editor.Storage(), Asset);
				Editor.Engine()->AddJob(m_pMapImageJob);
			}
			else if(Install == m_Installs.end() || Install->second.m_Asset.m_Checksum != Asset.m_Checksum ||
				(Install->second.m_State != EInstall::QUEUED && !Install->second.m_pRequest && !Install->second.m_pJob))
				m_MapAdd.reset();
		}
	}

	void Update(CMenus &Menus)
	{
		if(m_pMapImageJob && !m_MapAdd && m_pMapImageJob->Done())
			m_pMapImageJob.reset();
		if(!m_Started)
			return;
		CGameClient &Game = *Menus.GameClient();
		UpdateIndex(Game);
		UpdateInstalls(Menus, Game);
		UpdateApply(Game);
		UpdatePreviews(Game, time_get());
	}

	void Shutdown(IGraphics &Graphics)
	{
		if(m_pIndexRequest)
			m_pIndexRequest->Abort();
		if(m_pPreviewRequest)
			m_pPreviewRequest->Abort();
		if(m_pMapImageJob)
			m_pMapImageJob->Abort();
		for(auto &[Key, Install] : m_Installs)
			Cancel(Install);
		while(!m_Previews.empty())
			RetirePreview(Graphics, m_Previews.begin()->first);
	}
};

CAssetCatalog::CAssetCatalog() :
	m_pImpl(std::make_unique<CImpl>())
{
}

CAssetCatalog::~CAssetCatalog() = default;

void CAssetCatalog::Update(CMenus &Menus)
{
	m_pImpl->Update(Menus);
}

void CAssetCatalog::Render(CMenus &Menus, CUIRect View)
{
	m_pImpl->Render({&Menus, nullptr}, View);
}

CAssetCatalog &CAssetCatalog::ForGame(CGameClient &Game)
{
	return Game.m_Menus.m_AssetCatalog;
}

bool CAssetCatalog::IsMapEditorOpen(const CEditor &Editor) const
{
	return m_pImpl->IsMapEditorOpen(Editor);
}

void CAssetCatalog::OpenMapEditor(CEditor &Editor)
{
	m_pImpl->OpenMapEditor(Editor);
}

void CAssetCatalog::CloseMapEditor(CEditor &Editor)
{
	m_pImpl->CloseMapEditor(Editor);
}

void CAssetCatalog::RenderMapEditor(CEditor &Editor)
{
	if(Editor.m_Dialog != DIALOG_MAP_ASSET_CATALOG || !IsMapEditorOpen(Editor))
		return;
	CUi &Ui = *Editor.Ui();
	Ui.MapScreen();
	Ui.SetHotItem(this);
	Ui.SetHotScrollRegion(nullptr);

	CUIRect View = CFileBrowser::DrawDialogFrame(*Ui.Screen());
	CUIRect Title, Footer, CloseButton;
	View.HSplitTop(20.0f, &Title, &View);
	View.HSplitTop(5.0f, nullptr, &View);
	View.HSplitBottom(20.0f, &View, &Footer);
	View.HSplitBottom(5.0f, &View, nullptr);
	Title.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f), IGraphics::CORNER_ALL, 5.0f);
	Title.VMargin(10.0f, &Title);
	Ui.DoLabel(&Title, TCLocalize("Map Assets Catalog"), 12.0f, TEXTALIGN_ML);
	Footer.VSplitRight(60.0f, nullptr, &CloseButton);
	static CButtonContainer s_CloseButton;
	const bool CloseClicked = Editor.DoButton_Editor(&s_CloseButton, Localize("Close"), 0, &CloseButton, BUTTONFLAG_LEFT, nullptr);
	const bool EscapePressed = !Ui.IsPopupOpen() && Ui.ConsumeHotkey(CUi::HOTKEY_ESCAPE);
	if(CloseClicked || EscapePressed)
	{
		CloseMapEditor(Editor);
		return;
	}
	m_pImpl->Render({nullptr, &Editor}, View);
}

void CAssetCatalog::FinishMapEditor(CEditor &Editor, bool Active)
{
	m_pImpl->FinishMapEditor(Editor, Active);
}

void CAssetCatalog::Shutdown(CMenus &Menus)
{
	m_pImpl->Shutdown(*Menus.Graphics());
}

