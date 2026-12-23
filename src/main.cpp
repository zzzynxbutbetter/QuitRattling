namespace
{
	bool InitPlugin(const F4SE::LoadInterface* a_f4se)
	{
		static std::once_flag once;
		std::call_once(once, [&]() {
			F4SE::Init(a_f4se);
			REX::INFO("Loaded on runtime {}", a_f4se->RuntimeVersion().string());
		});

		return true;
	}
}

// Pre-NG F4SE (0.6.23) asks the plugin to identify itself through this export.
F4SE_PLUGIN_QUERY(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
	const auto data = F4SE::PluginVersionData::GetSingleton();
	a_info->infoVersion = F4SE::PluginInfo::kVersion;
	a_info->name = data->GetPluginName().data();
	a_info->version = data->GetPluginVersion().pack();

	return a_f4se->RuntimeVersion() >= REL::Version(F4SE::RUNTIME_1_10_163);
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	return InitPlugin(a_f4se);
}

// NG/AE only; pre-NG F4SE never calls this.
F4SE_PLUGIN_PRELOAD(const F4SE::LoadInterface* a_f4se)
{
	return InitPlugin(a_f4se);
}
