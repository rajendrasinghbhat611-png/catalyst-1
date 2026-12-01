#include <stdafx.hpp>

namespace features::esp {

	bool bomb::get_planted( planted& out ) const
	{
		for ( const auto& entry : systems::g_entities.by_type( systems::entities::type::bomb ) )
		{
			const auto ticking = g::memory.read<bool>( entry.ptr + SCHEMA( "C_PlantedC4", "m_bBombTicking"_hash ) );
			const auto defused = g::memory.read<bool>( entry.ptr + SCHEMA( "C_PlantedC4", "m_bBombDefused"_hash ) );

			if ( !ticking && !defused )
			{
				continue;
			}

			const auto scene = g::memory.read<std::uintptr_t>( entry.ptr + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) );
			if ( !scene )
			{
				continue;
			}

			out.entity = entry.ptr;
			out.origin = g::memory.read<math::vector3>( scene + SCHEMA( "CGameSceneNode", "m_vecAbsOrigin"_hash ) );
			out.blow_time = g::memory.read<float>( entry.ptr + SCHEMA( "C_PlantedC4", "m_flC4Blow"_hash ) );
			out.timer_length = g::memory.read<float>( entry.ptr + SCHEMA( "C_PlantedC4", "m_flTimerLength"_hash ) );
			out.defuse_countdown = g::memory.read<float>( entry.ptr + SCHEMA( "C_PlantedC4", "m_flDefuseCountDown"_hash ) );
			out.site = g::memory.read<int>( entry.ptr + SCHEMA( "C_PlantedC4", "m_nBombSite"_hash ) );
			out.being_defused = g::memory.read<bool>( entry.ptr + SCHEMA( "C_PlantedC4", "m_bBeingDefused"_hash ) );
			out.cannot_defuse = g::memory.read<bool>( entry.ptr + SCHEMA( "C_PlantedC4", "m_bCannotBeDefused"_hash ) );
			out.defused = defused;

			return true;
		}

		return false;
	}

	void bomb::on_render( zdraw::draw_list& draw_list )
	{
		const auto& cfg = settings::g_esp.m_bomb;
		if ( !cfg.enabled )
		{
			return;
		}

		const auto global_vars = g::memory.read<std::uintptr_t>( g::offsets.global_vars );
		if ( !global_vars )
		{
			return;
		}

		planted p{};
		if ( !this->get_planted( p ) )
		{
			return;
		}

		const auto now = g::memory.read<float>( global_vars + od::gvars::curtime );
		p.remaining = p.blow_time > 0.0f ? std::max( 0.0f, p.blow_time - now ) : 0.0f;

		const auto defuse_left = p.being_defused && p.defuse_countdown > 0.0f
			? std::max( 0.0f, p.defuse_countdown - now )
			: 0.0f;

		auto color = cfg.color.value;
		if ( p.being_defused && cfg.defuse_alert )
		{
			color = cfg.defuse_color.value;
		}

		const auto [screen_w, screen_h] = zdraw::get_display_size( );
		const auto sw = static_cast< float >( screen_w );
		const auto sh = static_cast< float >( screen_h );
		const auto screen = systems::g_view.project( p.origin );

		constexpr auto cull{ 16.0f };
		const auto on_screen = systems::g_view.projection_valid( screen )
			&& screen.x >= -cull && screen.x <= sw + cull
			&& screen.y >= -cull && screen.y <= sh + cull;

		// planted out of view: draw a direction marker so the plant spot can still be found
		if ( !on_screen )
		{
			this->draw_offscreen( draw_list, p, color, cfg.timer, defuse_left );
			return;
		}

		constexpr auto marker{ 5.0f };

		// plant location marker: pin line + diamond around the exact plant spot
		const float diamond[]{
			screen.x, screen.y - marker - 1.0f,
			screen.x + marker, screen.y,
			screen.x, screen.y + marker + 1.0f,
			screen.x - marker, screen.y
		};

		draw_list.add_line( screen.x, screen.y, screen.x, screen.y - 16.0f, color, 1.5f );
		draw_list.add_polyline( diamond, color, true, 1.5f );
		draw_list.add_rect_filled( screen.x - 2.0f, screen.y - 2.0f, 4.0f, 4.0f, color );

		auto y = screen.y + marker + 3.0f;

		auto centered = [ & ]( std::string_view text, const zdraw::rgba& col )
			{
				const auto [tw, th] = zdraw::measure_text( text );
				draw_list.add_text( screen.x - tw * 0.5f, y, text, nullptr, col );
				y += th + 1.0f;
			};

		const auto site = std::format( "BOMB {}", p.site == 0 ? "A" : "B" );
		centered( site, color );

		if ( p.defused )
		{
			centered( "DEFUSED", color );
			return;
		}

		if ( cfg.timer && p.remaining > 0.0f )
		{
			centered( std::format( "{:.1f}s", p.remaining ), color );

			constexpr auto bar_w{ 64.0f };
			constexpr auto bar_h{ 3.0f };
			const auto length = p.timer_length > 0.0f ? p.timer_length : 40.0f;
			const auto frac = std::clamp( p.remaining / length, 0.0f, 1.0f );

			draw_list.add_rect_filled( screen.x - bar_w * 0.5f - 1.0f, y - 1.0f, bar_w + 2.0f, bar_h + 2.0f, zdraw::rgba{ 0, 0, 0, 160 } );
			draw_list.add_rect_filled( screen.x - bar_w * 0.5f, y, bar_w * frac, bar_h, color );
			y += bar_h + 4.0f;
		}

		if ( p.being_defused && cfg.defuse_alert )
		{
			centered( std::format( "DEFUSING {:.1f}s", defuse_left ), cfg.defuse_color.value );
		}
		else if ( p.cannot_defuse )
		{
			centered( "NOT DEFUSABLE", zdraw::rgba{ 235, 95, 95, 255 } );
		}

		if ( cfg.distance )
		{
			const auto meters = systems::g_view.origin( ).distance( p.origin ) * 0.01905f;
			centered( std::format( "{:.0f}m", meters ), color );
		}
	}

	void bomb::draw_offscreen( zdraw::draw_list& draw_list, const planted& p, const zdraw::rgba& color, bool show_timer, float defuse_left ) const
	{
		const auto eye = systems::g_view.origin( );
		const auto angles = systems::g_view.angles( );

		if ( !std::isfinite( angles.y ) )
		{
			return;
		}

		const auto delta = p.origin - eye;
		if ( delta.length_sqr( ) < 1.0f )
		{
			return;
		}

		const auto dir = delta.normalized( );

		constexpr auto rad2deg{ 180.0f / std::numbers::pi_v<float> };
		constexpr auto deg2rad{ std::numbers::pi_v<float> / 180.0f };

		const auto target_yaw = std::atan2( dir.y, dir.x ) * rad2deg;
		const auto target_pitch = -std::asin( std::clamp( dir.z, -1.0f, 1.0f ) ) * rad2deg;

		auto yaw_delta = target_yaw - angles.y;
		while ( yaw_delta > 180.0f )
		{
			yaw_delta -= 360.0f;
		}
		while ( yaw_delta < -180.0f )
		{
			yaw_delta += 360.0f;
		}

		auto ox = std::sin( yaw_delta * deg2rad );
		auto oy = std::sin( ( target_pitch - angles.x ) * deg2rad );

		// directly behind the camera: park the marker at the bottom edge
		if ( std::fabs( ox ) + std::fabs( oy ) < 0.15f )
		{
			ox = 0.0f;
			oy = 1.0f;
		}

		const auto [screen_w, screen_h] = zdraw::get_display_size( );
		const auto sw = static_cast< float >( screen_w );
		const auto sh = static_cast< float >( screen_h );

		constexpr auto edge{ 54.0f };
		const auto rx = std::max( sw * 0.5f - edge, 32.0f );
		const auto ry = std::max( sh * 0.5f - edge, 32.0f );

		const auto scale = 1.0f / std::max( std::fabs( ox ) / rx, std::fabs( oy ) / ry );

		const auto px = sw * 0.5f + ox * scale;
		const auto py = sh * 0.5f + oy * scale;

		const auto len = std::sqrt( ox * ox + oy * oy );
		const auto nx = ox / len;
		const auto ny = oy / len;

		constexpr auto head{ 13.0f };
		constexpr auto half{ 7.0f };

		draw_list.add_triangle_filled(
			px + nx * head, py + ny * head,
			px - ny * half, py + nx * half,
			px + ny * half, py - nx * half,
			color );

		std::vector<std::string> lines{};
		lines.push_back( std::format( "{} {:.0f}m", p.site == 0 ? "A" : "B", eye.distance( p.origin ) * 0.01905f ) );

		if ( p.defused )
		{
			lines.push_back( "DEFUSED" );
		}
		else
		{
			if ( show_timer && p.remaining > 0.0f )
			{
				lines.push_back( std::format( "{:.1f}s", p.remaining ) );
			}

			if ( p.being_defused )
			{
				lines.push_back( std::format( "DEFUSING {:.1f}s", defuse_left ) );
			}
		}

		auto total = 0.0f;
		for ( const auto& line : lines )
		{
			total += zdraw::measure_text( line ).second + 1.0f;
		}

		auto y = ny > 0.0f ? py + head + 4.0f : py - head - 6.0f - total;

		for ( const auto& line : lines )
		{
			const auto [tw, th] = zdraw::measure_text( line );
			draw_list.add_text( px - tw * 0.5f, y - 1.0f, line, nullptr, zdraw::rgba{ 0, 0, 0, 180 } );
			draw_list.add_text( px - tw * 0.5f, y, line, nullptr, color );
			y += th + 1.0f;
		}
	}

} // namespace features::esp
